/* No guest inspection. Only fixed native records on producers; all control
 * reads, epoch commands and disk writes belong to this independent worker. */
#include <sys/eventfd.h>
#include <poll.h>
#define ED_DIR "/data/storage/el2/base/haps/entry/files/sdkdex/"
#define ED_CAP 8192
static atomic_int ed_wake,ed_every_frame;
static pthread_cond_t ed_owner_changed=PTHREAD_COND_INITIALIZER;
/* Both fields are protected by touch_lock. A live setting change must not
 * switch the notifier while the owner is asleep on the other mechanism. */
static bool ed_ready,ed_polling;
static void play_touch_controls(void);
static atomic_int ed_fd=-1;
#ifdef BANDORI_DIAGNOSTICS
static atomic_int ed_observe;
static atomic_uint_fast64_t ed_wake_sent,ed_wake_failed,ed_owner_wakes;
struct ed_row {uint64_t seq,host,enqueue,drain,construct_begin,construct,end;int ok,consumed;};
static struct ed_row ed_rows[ED_CAP];
static pthread_mutex_t ed_lock=PTHREAD_MUTEX_INITIALIZER;
static unsigned ed_head,ed_tail;
static atomic_uint_fast64_t ed_lost;
#endif

/* Called with touch_lock held after a successful enqueue or a budget stop.
 * The default path coalesces notifications, not events. Existing opt-in
 * eventfd users retain that wake mechanism. Never wait on the producer. */
static void ed_notify_and_unlock(void){
 /* New input cuts short a diagnostic tap, including on the FFRT consumer. */
 touch_defer_until=0;
 if(touch_worker_active()){
  pthread_cond_signal(&touch_worker_changed);
  pthread_mutex_unlock(&touch_lock);
  return;
 }
 if(!ed_polling){
  if(!ed_ready){ed_ready=true;pthread_cond_signal(&ed_owner_changed);}
  pthread_mutex_unlock(&touch_lock);
  return;
 }
 pthread_mutex_unlock(&touch_lock);
 uint64_t one=1;ssize_t rc;
 do{rc=write(ed_fd,&one,sizeof one);}while(rc<0&&errno==EINTR);
#ifdef BANDORI_DIAGNOSTICS
 if(rc==sizeof one)atomic_fetch_add(&ed_wake_sent,1);
 else if(errno!=EAGAIN)atomic_fetch_add(&ed_wake_failed,1);
#endif
}

static bool ed_wait_owner(void){
 /* Outside the GIL. Keep looper work on its own clock even if input wakes
  * the owner early. Always bound the wait so a busy queue can't starve it. */
 static uint64_t next_tick;
 uint64_t now=perf_now();
 if(!next_tick)next_tick=now+100000000ull;
 pthread_mutex_lock(&touch_lock);
 uint64_t deadline=next_tick;
 if(touch_defer_until&&!touch_worker_active()&&touch_defer_until<deadline)deadline=touch_defer_until;
 if(ed_ready||deadline<=now||!atomic_load(&ed_wake)||ed_fd<0){
  if(!ed_ready&&deadline>now){
   struct timespec until=touch_timeout(deadline-now);
   while(!ed_ready&&pthread_cond_timedwait(&ed_owner_changed,&touch_lock,&until)==0){}
  }
  ed_ready=false;
 }else{
  ed_polling=true;
  pthread_mutex_unlock(&touch_lock);
  struct pollfd p={.fd=ed_fd,.events=POLLIN};
  int ms=(int)((deadline-now+999999ull)/1000000ull);
  if(poll(&p,1,ms)>0&&(p.revents&POLLIN)){
   uint64_t count;
   if(read(ed_fd,&count,sizeof count)==sizeof count){
#ifdef BANDORI_DIAGNOSTICS
    atomic_fetch_add(&ed_owner_wakes,1);
#endif
   }
  }
  pthread_mutex_lock(&touch_lock);
  ed_polling=false;
 }
 now=perf_now();
 /* Consume an expired timeout once, even when a paused VM cannot drain. */
 if(touch_defer_until<=now)touch_defer_until=0;
 pthread_mutex_unlock(&touch_lock);
 if(now<next_tick)return false;
 next_tick=now+100000000ull;
 return true;
}
#ifdef BANDORI_DIAGNOSTICS
static void ed_record(struct ed_row row){
 if(!atomic_load(&ed_observe))return;
 if(pthread_mutex_trylock(&ed_lock)){atomic_fetch_add(&ed_lost,1);return;}
 unsigned next=(ed_tail+1)%ED_CAP;
 if(next==ed_head)atomic_fetch_add(&ed_lost,1);
 else{ed_rows[ed_tail]=row;ed_tail=next;}
 pthread_mutex_unlock(&ed_lock);
}
extern void sdk_input_play_snapshot(uint64_t *);
#endif
static int ed_flag_default(const char *name,int value){
 char path[256];snprintf(path,sizeof path,ED_DIR "%s",name);FILE *f=fopen(path,"r");
 if(f){(void)fscanf(f,"%d",&value);fclose(f);}return value==1;
}
static int ed_flag(const char *name){return ed_flag_default(name,0);}
static void ed_controls(void){
 multitouch_poll();
 play_touch_controls();
 int worker=ed_flag("touch-drain-worker");
 int wake=ed_flag("enqueue-drain-wake");
 atomic_store(&ed_every_frame,ed_flag("perf-touch-every-frame"));
 pthread_mutex_lock(&touch_lock);
 int switched=atomic_exchange(&touch_worker_enabled,worker)!=worker;
 if(atomic_exchange(&ed_wake,wake)!=wake)switched=1;
 if(switched&&touch_head!=touch_tail)ed_notify_and_unlock();
 else pthread_mutex_unlock(&touch_lock);
#ifdef BANDORI_DIAGNOSTICS
 atomic_store(&ed_observe,ed_flag("enqueue-drain-observe"));
 atomic_store(&input_obs_enabled,atomic_load(&ed_observe));
 input_obs_flush();
#endif
}

static void *ed_worker(void *unused){
 (void)unused;
#ifdef BANDORI_DIAGNOSTICS
 unsigned long long command=0,epoch=0;int scene=4;
 const char *scenes[]={"home_menu","song_selection_loading","playing","result","other"};
#endif
 for(;;){
  struct timespec delay={1,0};nanosleep(&delay,NULL);
  ed_controls();
  extern void perf_audio_controls(void);perf_audio_controls();
#ifdef BANDORI_DIAGNOSTICS
  uint64_t now=perf_now();
  /* Explicit human-declared stage only. A stale PID or sequence is rejected.
   * No scene name traversal, input-density heuristic or nativeRender hook. */
  FILE *f=fopen(ED_DIR "scene-epoch-command","r");
  if(f){int pid=-1,value=-1;unsigned long long serial=0;char extra;
   if(fscanf(f,"%d %llu %d %c",&pid,&serial,&value,&extra)==3&&pid==getpid()&&serial>command&&value>=0&&value<5){command=serial;scene=value;epoch++;}
   fclose(f);
  }
  f=fopen(ED_DIR "scene-epochs.csv","a");
  if(f){fseek(f,0,SEEK_END);if(!ftell(f))fputs("pid,mono_ns,epoch,command,scene,source,automatic_scene_available\n",f);
   fprintf(f,"%d,%llu,%llu,%llu,%s,%s,0\n",getpid(),(unsigned long long)now,epoch,command,scenes[scene],command?"operator_declared":"unknown");fclose(f);}
  f=fopen(ED_DIR "enqueue-drain-events.csv","a");
  if(f){fseek(f,0,SEEK_END);if(!ftell(f))fputs("pid,seq,host_ns,enqueue_ns,drain_ns,construct_begin_ns,construct_ns,return_ns,ok,consumed\n",f);
   for(unsigned n=0;n<ED_CAP;n++){
    struct ed_row row;pthread_mutex_lock(&ed_lock);int have=ed_head!=ed_tail;
    if(have){row=ed_rows[ed_head];ed_head=(ed_head+1)%ED_CAP;}pthread_mutex_unlock(&ed_lock);
    if(!have)break;
    fprintf(f,"%d,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%d,%d\n",getpid(),(unsigned long long)row.seq,(unsigned long long)row.host,(unsigned long long)row.enqueue,(unsigned long long)row.drain,(unsigned long long)row.construct_begin,(unsigned long long)row.construct,(unsigned long long)row.end,row.ok,row.consumed);
   }fclose(f);}
  uint64_t values[8];sdk_input_play_snapshot(values);
  f=fopen(ED_DIR "enqueue-drain-counters.csv","a");
  if(f){fseek(f,0,SEEK_END);if(!ftell(f))fputs("pid,mono_ns,wake_enabled,observe_enabled,queued,injected,failed,dropped,depth,drain_calls,drained,unpaired,wake_sent,wake_failed,owner_wakes,trace_lost\n",f);
   fprintf(f,"%d,%llu,%d,%d,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu\n",getpid(),(unsigned long long)now,atomic_load(&ed_wake),atomic_load(&ed_observe),(unsigned long long)values[0],(unsigned long long)values[1],(unsigned long long)values[2],(unsigned long long)values[3],(unsigned long long)values[4],(unsigned long long)values[5],(unsigned long long)values[6],(unsigned long long)values[7],(unsigned long long)atomic_load(&ed_wake_sent),(unsigned long long)atomic_load(&ed_wake_failed),(unsigned long long)atomic_load(&ed_owner_wakes),(unsigned long long)atomic_load(&ed_lost));fclose(f);}
#endif
 }
 return NULL;
}
static void ed_start(void){
 static int started;if(started)return;started=1;
 ed_fd=eventfd(0,EFD_NONBLOCK|EFD_CLOEXEC);
#ifdef BANDORI_DIAGNOSTICS
 const char *names[]={"enqueue-drain-wake","enqueue-drain-observe","scene-epoch-command"};
 for(unsigned i=0;i<3;i++){char path[256];snprintf(path,sizeof path,ED_DIR "%s",names[i]);FILE *f=fopen(path,"wx");if(f){fputs(i==2?"0 0 4\n":"0\n",f);fclose(f);chmod(path,0666);}}
#endif
 ed_controls(); /* Honor persisted input modes from the first event. */
 pthread_t thread;if(pthread_create(&thread,NULL,ed_worker,NULL)==0)pthread_detach(thread);
}
