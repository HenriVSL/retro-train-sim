# Rata simcli + core tests - NMAKE makefile (Visual C++ 6.0).
# Build in the VM:  ~/Documents/86box/samba/w98 build 'rata\simcli'
# /Op + one float op per statement in the core (core/rt_math.h): results bit-identical to the Mac build.
CFLAGS = /nologo /W3 /O2 /G6 /Op /DWIN32
CORE   = obj\rt_arena.obj obj\rt_path.obj obj\rt_stock.obj obj\rt_train.obj obj\rt_sim.obj
CORE   = $(CORE) obj\rt_signal.obj obj\rt_jkv.obj
CORE   = $(CORE) obj\rt_service.obj obj\rt_vigil.obj obj\rt_score.obj obj\rt_autopilot.obj
CORE   = $(CORE) obj\rt_aid.obj
T1CORE = obj\rt_pathload.obj obj\rt_svc.obj
HDRS   = ..\core\*.h ..\core\tests\test_paths.h

all: obj simcli.exe rt_tests.exe

simcli.exe: obj $(CORE) $(T1CORE) obj\test_paths.obj obj\simcli.obj
	link /nologo /subsystem:console /out:simcli.exe obj\simcli.obj obj\test_paths.obj $(CORE) $(T1CORE)

rt_tests.exe: obj $(CORE) $(T1CORE) obj\test_paths.obj obj\test_main.obj obj\test_signal.obj obj\test_service.obj obj\test_aid.obj obj\test_t16.obj obj\test_t19.obj obj\test_t22.obj obj\test_t25.obj
	link /nologo /subsystem:console /out:rt_tests.exe obj\test_main.obj obj\test_paths.obj obj\test_signal.obj obj\test_service.obj obj\test_aid.obj obj\test_t16.obj obj\test_t19.obj obj\test_t22.obj obj\test_t25.obj $(CORE) $(T1CORE)

obj:
	-mkdir obj

$(CORE) $(T1CORE) obj\test_paths.obj obj\test_main.obj obj\test_signal.obj obj\test_service.obj obj\test_aid.obj obj\test_t16.obj obj\test_t19.obj obj\test_t22.obj obj\test_t25.obj obj\simcli.obj: $(HDRS)

{..\core}.cpp{obj}.obj:
	cl $(CFLAGS) /c /Fo$@ $<

{..\core\tests}.cpp{obj}.obj:
	cl $(CFLAGS) /c /Fo$@ $<

{.}.cpp{obj}.obj:
	cl $(CFLAGS) /c /Fo$@ $<

clean:
	-del obj\*.obj
	-del simcli.exe
	-del rt_tests.exe
