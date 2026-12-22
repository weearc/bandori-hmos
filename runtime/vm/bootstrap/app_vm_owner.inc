/* Included only in the app-owned runtime. Diagnostics never own this VM. */
static _Atomic(struct dvm *) app_vm;
static atomic_int app_window_ready;
/* Zero is unknown, odd epochs are foreground, positive even epochs are
 * background. UINT64_MAX is terminal, so replay cannot revive a retired VM. */
static _Atomic uint64_t app_visibility;
static atomic_ullong app_vm_serial;
static atomic_int app_owner_claimed;
extern void dvm_lifetime_note(struct dvm *,const char *);
extern void login_panel_unbind(struct dvm *);
extern int login_panel_get_state(char *,size_t);

__attribute__((visibility("default"))) void sdk_app_vm_window_ready(void){atomic_store(&app_window_ready,1);}
__attribute__((visibility("default"))) void sdk_app_vm_set_foreground(int yes){
 uint64_t state=atomic_load(&app_visibility);
 while(state!=UINT64_MAX){
  if(state&&(state&1)==(yes!=0))return;
  uint64_t next=state?state+1:(yes?1:2);
  if(atomic_compare_exchange_weak(&app_visibility,&state,next))return;
 }
}
__attribute__((visibility("default"))) uint64_t sdk_app_vm_background_epoch(void){
 uint64_t state=atomic_load(&app_visibility);
 return (state&1)?0:state;
}
__attribute__((visibility("default"))) int sdk_app_vm_should_destroy(void){return atomic_load(&app_visibility)==UINT64_MAX;}
__attribute__((visibility("default"))) int sdk_app_vm_is_foreground(void){
 uint64_t state=atomic_load(&app_visibility);
 return state!=UINT64_MAX&&(state&1);
}
__attribute__((visibility("default"))) void sdk_app_vm_destroy_request(void){atomic_store(&app_visibility,UINT64_MAX);}

static void app_owner_wait(struct dvm *vm){
 unsigned depth=dvm_gil_unlock_all(vm);
 struct timespec tick={0,100000000};nanosleep(&tick,NULL);
 dvm_gil_relock(vm,depth);
}
static void app_owner_publish(struct dvm *vm){
 atomic_store(&app_vm,vm);atomic_store(&app_vm_serial,vm->serial);
 dvm_lifetime_note(vm,"APP_VM_CREATED owner=EntryAbility");
}
static bool app_owner_wait_window(struct dvm *vm){
 while(!sdk_app_vm_should_destroy()&&!atomic_load(&app_window_ready))app_owner_wait(vm);
 if(sdk_app_vm_should_destroy())return false;
 dvm_lifetime_note(vm,"APP_VM_WINDOW_READY");return true;
}
static void app_owner_retire(struct dvm *vm){
 if(!vm)return;
 /* Boot failures retain ownership and evidence; a diagnostic cannot destroy it. */
 if(!sdk_app_vm_should_destroy())dvm_lifetime_note(vm,"APP_VM_OWNER_IDLE awaiting_onDestroy");
 while(!sdk_app_vm_should_destroy())app_owner_wait(vm);
 dvm_lifetime_note(vm,"APP_VM_DESTROY owner=EntryAbility.onDestroy");
 atomic_store(&app_vm,NULL);
 login_panel_unbind(vm);
 jni_bridge_shutdown(vm);dvm_destroy(vm);
}
static const char *app_diagnostic_snapshot(const char *kind){
 static _Thread_local char report[4096];char state[2048];
 login_panel_get_state(state,sizeof state);
 snprintf(report,sizeof report,"SDK_LOGIN_TRACE\nAPP_VM_DIAGNOSTIC kind=%s attached=%d vm=%p serial=%llu creates_vm=0 unbinds_vm=0\n%s\nRESULT login diagnostic stopped; app VM retained\n",
   kind,atomic_load(&app_vm)!=NULL,(void*)atomic_load(&app_vm),
   (unsigned long long)atomic_load(&app_vm_serial),state);
 return report;
}
__attribute__((visibility("default"))) const char *sdk_login_trace_run(const char *dir){(void)dir;return app_diagnostic_snapshot("login");}
__attribute__((visibility("default"))) const char *sdk_trace_run(const char *dir){(void)dir;return app_diagnostic_snapshot("sdk");}
