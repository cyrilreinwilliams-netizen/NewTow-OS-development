# NEWTOWOS — what should be noted for the coders that use AI 

# should be accounted
 1. use QEMU, grab a screendump through the monitor, and OCR'd the text back to confirm it matches what the code should print (rather than just trusting the compile  succeeded). do the same for everything.
 2. programmers (humans) are responsible for compiling .pes files in our OS 
 3. this OS is paid for since we dont include adds (no monthly subscriptions) 

# stages (see project plan)
1. ~~GDT + IDT + interrupt handling~~ -- done (Stage 2)
2. ~~Physical memory manager~~ -- done (Stage 3)
3. ~~Paging / virtual memory~~ -- done (Stage 4)
4. ~~Heap allocator~~ -- done (Stage 5)
5. ~~Block device driver + filesystem (PESFS)~~ -- done (Stage 6)
6. `.pes` executable loader -- done (this stage); **ring 3 process model still open**:
   GDT user code/data segments, a TSS, a syscall entry gate, and per-process page
   directories so more than one program can be resident and none of them can take
   the kernel down with it
7. add the ring 3 to the os for secure boot and secure 
8. USB stack + WiFi chipset driver + boot-gate check

# fast / quckness 
 always be quick so we can do this OS peoject quickly 