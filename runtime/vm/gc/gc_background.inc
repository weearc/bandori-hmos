/* Called with the GIL by the app owner after a successful onStop. Pressure
 * comes from the existing allocator counters; allocation and frame dispatch
 * do not need to schedule, measure, or run a collection. */
static size_t gc_live_charge(const struct vm_arena_diagnostic *arena){
 size_t bytes=0;
 for(unsigned i=0;i<VM_ARENA_HISTOGRAM_BINS;i++)bytes+=arena->bins[i].live_charge;
 return bytes;
}

static const char *gc_background_pressure(size_t previous){
 struct vm_arena_diagnostic arena;
 struct vm_external_snapshot external;
 vm_arena_diagnostic_snapshot(&arena);
 vm_external_snapshot(&external);
 if(arena.used>arena.ordinary_limit*7/10)return "ordinary_70pct";
 if(external.bytes>external.limit*7/10)return "external_70pct";
 if(gc_live_charge(&arena)>=previous+GC_YOUNG_TRIGGER_BYTES)return "growth_24MiB";
 return NULL;
}

void dvm_gc_background_tick(struct dvm *vm,uint64_t epoch){
 static uint64_t attempted,last_check;
 static size_t previous;
 if(gc_fast_running||perf_frame_in_progress()||dvm_exception(vm)||dvm_is_stopping(vm))return;
 gc_fast_deferred_poll(vm);
 if(attempted==epoch)return;
 uint64_t now=dvm__now_ms();
 if(now-last_check<1000)return;
 last_check=now;
 gc_fast_configuration(vm,false);
 if(!gc_fast_enabled||!vm->gc||epoch!=sdk_app_vm_background_epoch())return;

 int requested=0;
 FILE *manual=fopen(GC_FAST_DIR "gc-collection-now","r");
 if(manual){(void)fscanf(manual,"%d",&requested);fclose(manual);}
 const char *reason=requested==1?"manual_debug":gc_background_pressure(previous);
 if(!reason||!perf_gc_allowed(0))return;

 /* One attempt per background transition. Do not loop on a retained graph
  * or keep retrying a failed root enumeration under the same pressure. */
 attempted=epoch;
#ifdef BANDORI_DIAGNOSTICS
 if(!gc_young_selftested){
  if(!perf_guard_selftest()||!gc_young_selftest(vm)){
   gc_fast_rollback_latched=true;
   gc_fast_enabled=false;
   FILE *off=fopen(GC_FAST_DIR "gc-collection-enabled","w");
   if(off){fputs("0\n",off);fclose(off);}
   return;
  }
  gc_young_selftested=true;
 }
#endif
 gc_background_epoch=epoch;
 bool complete=dvm_gc_fast_collect(vm,reason);
 gc_background_epoch=0;
 if(!complete)return;
 struct vm_arena_diagnostic arena;
 vm_arena_diagnostic_snapshot(&arena);
 previous=gc_live_charge(&arena);
 if(requested==1){
  manual=fopen(GC_FAST_DIR "gc-collection-now","w");
  if(manual){fputs("0\n",manual);fclose(manual);}
 }
}
