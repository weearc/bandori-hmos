/* Optional pooled consumer. Queue normalization/injection remain unchanged.
 * No FFRT wait/yield while VM TLS/GIL is active; ordinary OS sleep only after
 * releasing the GIL. One long-lived pool task, not a new pthread per input. */
#include <ffrt/task.h>
#include "gc_observ_core.h"
extern int sdk_app_vm_is_foreground(void);
extern void gco_emit(unsigned,uint64_t,int,int,int,int,uint64_t,uint64_t) __attribute__((weak));
static atomic_int touch_worker_enabled,touch_worker_stop,touch_worker_running;
static atomic_uint touch_drain_owner;
static void drain_touches_impl(state *,bool);
static pthread_cond_t touch_worker_changed=PTHREAD_COND_INITIALIZER;
/* The owner holds the GIL. Publish under touch_lock too so a paused worker
 * can sleep without taking the GIL or polling a non-empty queue. */
static void touch_publish(state *s){
 pthread_mutex_lock(&touch_lock);
 frame_touch_state=s;
 if(s&&touch_head!=touch_tail)pthread_cond_signal(&touch_worker_changed);
 pthread_mutex_unlock(&touch_lock);
}
static bool touch_worker_active(void){
 return atomic_load(&touch_worker_enabled)&&atomic_load(&touch_worker_running)&&!atomic_load(&touch_worker_stop);
}
static void touch_worker_run(void *arg){
 state *s=*(state **)((char*)arg+sizeof(ffrt_function_header_t));
 for(;;){
  /* Sleep with no VM state borrowed. The producer, mode switch and shutdown
   * all signal under touch_lock. A queue that was already nonempty is ready. */
  pthread_mutex_lock(&touch_lock);
  while(!atomic_load(&touch_worker_stop)){
   if(!atomic_load(&touch_worker_enabled)||frame_touch_state!=s||touch_head==touch_tail){
    pthread_cond_wait(&touch_worker_changed,&touch_lock);
   }else if(touch_defer_until){
    uint64_t now=perf_now();
    if(now>=touch_defer_until)break;
    struct timespec until=touch_timeout(touch_defer_until-now);
    pthread_cond_timedwait(&touch_worker_changed,&touch_lock,&until);
   }else break;
  }
  bool stop=atomic_load(&touch_worker_stop);
  pthread_mutex_unlock(&touch_lock);
  if(stop)break;
#ifdef BANDORI_DIAGNOSTICS
  uint64_t began=perf_now();
#endif
  unsigned empty=0;int outcome=0;
  if(atomic_compare_exchange_strong_explicit(&touch_drain_owner,&empty,2,memory_order_acquire,memory_order_relaxed)){
   outcome=1;
   if(dvm_gil_try_acquire(s->vm)){
    outcome=3;
    if(touch_worker_active()&&frame_touch_state==s&&sdk_app_vm_is_foreground()&&!sdk_app_vm_should_destroy()&&
       !dvm_exception(s->vm)&&!jni_bridge_pending(s->bridge)){
     outcome=2;drain_touches_impl(s,true);
    }
    dvm_gil_release(s->vm);
   }
   atomic_store_explicit(&touch_drain_owner,0,memory_order_release);
  }
#ifdef BANDORI_DIAGNOSTICS
  if(gco_emit)gco_emit(GCO_REJECT,0,6,outcome,0,0,began,perf_now());
#endif
  /* Never spin on GIL contention, a paused VM or a pending exception. */
  if(outcome==2)continue;
  struct timespec delay={0,outcome==3?10000000:1000000};
  nanosleep(&delay,NULL);
 }
 atomic_store_explicit(&touch_worker_running,0,memory_order_release);
}
static void touch_worker_destroy(void *arg){(void)arg;}
static bool touch_worker_start(state *s){
 if(atomic_exchange(&touch_worker_running,1))return false;
 ffrt_function_header_t *f=ffrt_alloc_auto_managed_function_storage_base(ffrt_function_kind_general);
 if(!f){atomic_store(&touch_worker_running,0);atomic_store(&touch_worker_enabled,0);return false;}
 memset(f,0,sizeof *f);f->exec=touch_worker_run;f->destroy=touch_worker_destroy;
 *(state **)((char*)f+sizeof *f)=s;atomic_store(&touch_worker_stop,0);
 ffrt_task_attr_t attr;ffrt_task_attr_init(&attr);ffrt_task_attr_set_name(&attr,"touch-drain");
 ffrt_task_attr_set_qos(&attr,ffrt_qos_user_initiated);
 ffrt_task_attr_set_stack_size(&attr,1024*1024);
 ffrt_submit_base(f,NULL,NULL,&attr);ffrt_task_attr_destroy(&attr);return true;
}
static void touch_worker_finish(state *s){
 pthread_mutex_lock(&touch_lock);
 atomic_store(&touch_worker_enabled,0);atomic_store_explicit(&touch_worker_stop,1,memory_order_release);
 pthread_cond_signal(&touch_worker_changed);
 pthread_mutex_unlock(&touch_lock);
 /* frame_touch_state was unpublished under the GIL. An in-flight render
  * drain may still hold this stack state over a native call's GIL drop. */
 unsigned depth=dvm_gil_held(s->vm)?dvm_gil_unlock_all(s->vm):0;
 while(atomic_load_explicit(&touch_worker_running,memory_order_acquire)||
       atomic_load_explicit(&touch_drain_owner,memory_order_acquire)){
  struct timespec delay={0,1000000};nanosleep(&delay,NULL);
 }
 if(depth)dvm_gil_relock(s->vm,depth);
}
