# Rata - root NMAKE makefile (Visual C++ 6.0). Build in the VM: ~/Documents/86box/samba/w98 build rata
# Targets: all (default: rata.exe + headless), rata.exe (Win98 front end), headless (simcli\Makefile: simcli.exe +
# rt_tests.exe; also buildable alone with w98 build 'rata\simcli'), clean (both).
# Stage 1: engine (copied from dev/jet, docs/ENGINE_COPY.md) -> engine\engine.lib (sdk\dx6guid.cpp, never dxguid.lib).
# Stage 2: sim core (core\*.cpp) with /Op like simcli (float rules: core/rt_math.h) -> obj\core\*.obj.
# Stage 3: front end (win98\*.cpp) -> obj\*.obj, linked into rata.exe.
CFLAGS = /nologo /W3 /O2 /G6 /DWIN32 /D_WINDOWS /Isdk /Iengine\core /Iengine\coll /Iengine\world /Iengine\rend \
         /Iengine\plat /Icore /Iwin98
CCORE  = /nologo /W3 /O2 /G6 /Op /DWIN32
LIBS   = user32.lib gdi32.lib winmm.lib ddraw.lib dsound.lib dinput.lib advapi32.lib

EOBJS  = engine\obj\e_base.obj engine\obj\e_math.obj engine\obj\e_log.obj engine\obj\e_cfg.obj \
         engine\obj\e_file.obj engine\obj\e_image.obj engine\obj\e_prof.obj engine\obj\e_coll.obj \
         engine\obj\e_world.obj engine\obj\e_mesh.obj engine\obj\e_tex.obj \
         engine\obj\e_rend.obj engine\obj\r_null.obj engine\obj\r_d3d6.obj \
         engine\obj\e_plat.obj engine\obj\e_input.obj engine\obj\e_audio.obj engine\obj\e_ui.obj \
         engine\obj\dx6guid.obj
COBJS  = obj\core\rt_arena.obj obj\core\rt_path.obj obj\core\rt_stock.obj obj\core\rt_train.obj obj\core\rt_sim.obj \
         obj\core\rt_signal.obj obj\core\rt_jkv.obj obj\core\rt_service.obj obj\core\rt_vigil.obj \
         obj\core\rt_score.obj obj\core\rt_autopilot.obj obj\core\rt_aid.obj obj\core\rt_pathload.obj obj\core\rt_svc.obj
GOBJS  = obj\main.obj obj\game.obj obj\controls.obj obj\scene.obj obj\panel.obj obj\art.obj obj\snd.obj obj\help.obj obj\options.obj obj\menus.obj
EHDRS  = engine\core\*.h engine\coll\*.h engine\world\*.h engine\rend\*.h engine\plat\*.h sdk\*.h
CHDRS  = core\*.h
GHDRS  = win98\*.h

# Default (T8): the game and the headless tools (simcli.exe + rt_tests.exe via simcli\Makefile, unchanged).
# Only the game: w98 build rata rata.exe
all: rata.exe headless

# 'headless', not 'simcli': a target named like the existing folder would always count as up to date
headless:
	cd simcli
	$(MAKE) /nologo all
	cd ..

rata.exe: obj obj\core engine\obj engine\engine.lib $(COBJS) $(GOBJS)
	link /nologo /subsystem:windows /out:rata.exe $(GOBJS) $(COBJS) engine\engine.lib $(LIBS)

# T11: the same game linked under another name, for VM tests while rata.exe is open elsewhere (e.g. a play-test
# PC running it from the share): w98 build rata rata_t.exe
rata_t.exe: obj obj\core engine\obj engine\engine.lib $(COBJS) $(GOBJS)
	link /nologo /subsystem:windows /out:rata_t.exe $(GOBJS) $(COBJS) engine\engine.lib $(LIBS)

engine\engine.lib: engine\obj $(EOBJS)
	lib /nologo /out:engine\engine.lib $(EOBJS)

obj:
	-mkdir obj

obj\core: obj
	-mkdir obj\core

engine\obj:
	-mkdir engine\obj

{engine\core}.cpp{engine\obj}.obj:
	cl $(CFLAGS) /c /Fo$@ $<

{engine\coll}.cpp{engine\obj}.obj:
	cl $(CFLAGS) /c /Fo$@ $<

{engine\world}.cpp{engine\obj}.obj:
	cl $(CFLAGS) /c /Fo$@ $<

{engine\rend}.cpp{engine\obj}.obj:
	cl $(CFLAGS) /c /Fo$@ $<

{engine\plat}.cpp{engine\obj}.obj:
	cl $(CFLAGS) /c /Fo$@ $<

{sdk}.cpp{engine\obj}.obj:
	cl $(CFLAGS) /c /Fo$@ $<

{core}.cpp{obj\core}.obj:
	cl $(CCORE) /c /Fo$@ $<

{win98}.cpp{obj}.obj:
	cl $(CFLAGS) /c /Fo$@ $<

$(EOBJS): $(EHDRS)
$(COBJS): $(CHDRS)
$(GOBJS): $(EHDRS) $(CHDRS) $(GHDRS)
obj\scene.obj: win98\scene_mdl.inl win98\scene_trk.inl win98\scene_trf.inl win98\scene_gal.inl

clean:
	-del engine\obj\*.obj
	-del engine\engine.lib
	-del obj\core\*.obj
	-del obj\*.obj
	-del rata.exe
	cd simcli
	$(MAKE) /nologo clean
	cd ..
