#!/usr/bin/env python3
"""Create an independent M2.2 source tree from unmodified M2.1, original USER and launcher.
Never edits the supplied baseline. Staging destination must not exist.
"""
from pathlib import Path
import shutil
import sys
def patch(path,old,new):
    s=path.read_text()
    if s.count(old)!=1:raise RuntimeError('unrecognized source: '+str(path)+' / '+old)
    path.write_text(s.replace(old,new))
def main(base,stage,launcher):
    here=Path(__file__).resolve().parents[1]
    if not (base/'src/guest.c').is_file():raise RuntimeError('missing M2.1 source')
    stage.mkdir(parents=True,exist_ok=False)
    for sub in ('src','tools','modules','tests','docs'):
        shutil.copytree(base/sub,stage/sub)
    for file in ('LICENSE','NO_CLAUDE.md'):
        shutil.copyfile(base/file,stage/file)
    (stage/'evidence').mkdir()
    mod=stage/'modules/user_msg'
    mod.mkdir(exist_ok=False)
    (mod/'fixtures').mkdir();(mod/'tests').mkdir();(mod/'evidence').mkdir()
    for item in ('user_msg.c','user_msg.h','tests/boot_demo.c','tests/boot_demo.h'):
        shutil.copyfile(here/item,mod/Path(item).name)
    for item in ('fixtures/msgdemo.S','fixtures/make_ne.py','fixtures/MSGDEMO.EXE','tests/test_msg.c','Makefile'):
        shutil.copyfile(here/item,mod/item)
    lmod=stage/'modules/launcher';lmod.mkdir()
    for file in ('launcher.c','launcher.h'):shutil.copyfile(launcher/'src'/file,lmod/file)
    shutil.copyfile(launcher/'README.md',lmod/'README.md')
    # In integrated trees the existing task API is shipped flat in modules/tasking.
    patch(mod/'Makefile','$(M)/tasking/src/task.c','$(M)/tasking/task.c')
    patch(mod/'Makefile','$(M)/tasking/src -I','$(M)/tasking -I')
    b=(here/'fixtures/MSGDEMO.EXE').read_bytes()
    (mod/'msgdemo_data.h').write_text('/* Original fixture: user_msg/fixtures/msgdemo.S */\nstatic const unsigned char um_exe[]={'+','.join(str(x) for x in b)+'};\n')
    guest=stage/'src/guest.c'
    patch(guest,'#include "guest.h"','#include "guest.h"\n#include "boot_demo.h"\n#include "msgdemo_data.h"')
    patch(guest,'static env e;', 'static env e;\nstatic uint32_t msgshot[UM_DEMO_W*UM_DEMO_H];')
    patch(guest,'CHECK(w31f_check(&e.volume)==W31F_OK);\n m2_log("M21 RAM FAT12',
          'CHECK(w31f_put(&e.volume,"MSGDEMO.EXE",um_exe,sizeof um_exe,W31F_CREATE)==W31F_OK);\n CHECK(w31f_check(&e.volume)==W31F_OK);\n m2_log("M21 RAM FAT12')
    patch(guest,'CHECK(file_test());','CHECK(file_test());\n CHECK(um_boot_demo(&e.volume,msgshot,m2_log));')
    patch(guest,'label(&cv,8,7,"RAM FAT12 / WIN16 / ARM64",0x203e46);',
          'label(&cv,8,7,"FAT12 / THREE WIN16 APPS / ARM64",0x203e46);\n'
          ' label(&cv,182,32,"MSGDEMO",0x203e46);\n'
          ' for(unsigned my=0;my<UM_DEMO_H;++my)for(unsigned mx=0;mx<UM_DEMO_W;++mx)\n'
          '   wm_fill(&cv,(wm_rect){181+(int)mx*3,45+(int)my*3,184+(int)mx*3,48+(int)my*3},msgshot[my*UM_DEMO_W+mx]);\n'
          ' label(&cv,182,86,"WM_PAINT",0x203e46);')
    patch(guest,'label(&cv,8,113,"KERNEL RESOURCE + USER + GDI PASS",0x203e46);',
          'label(&cv,8,113,"GUEST HWND / WM_PAINT / WM_CHAR",0x203e46);\n'
          ' label(&cv,8,124,"TEST-INJECTED KEY / EXIT 77",0x203e46);')
    kernel=stage/'src/kernel.c'
    patch(kernel,'inh Desk / M2.1','inh Desk / M2.2')
    patch(kernel,'ORIGINAL APPS / REAL USER-GDI / VOLATILE FAT','3 NE APPS / GUEST WNDPROC / VOLATILE FAT')
    for f in ('tools/build.sh','tests/host_render.sh'):
        script=stage/f
        patch(script,'-Imodules/app -Imodules/usergdi','-Imodules/app -Imodules/user_msg -Imodules/launcher -Imodules/usergdi')
        patch(script,'modules/app/app.c modules/usergdi','modules/app/app.c modules/launcher/launcher.c modules/user_msg/user_msg.c modules/user_msg/boot_demo.c modules/usergdi')
    script=stage/'tools/build.sh'
    patch(script,'inh Desk M2.1: native AArch64 kernel with reusable Win16 NE runtime and RAM FAT.',
          'inh Desk M2.2: native AArch64 kernel with guest-driven Win16 window procedures and volatile FAT12.')
    script=stage/'tools/package.py'
    s=script.read_text().replace('M2.0','M2.2');script.write_text(s)
    script=stage/'tests/qemu_kernel.py'
    patch(script,"for marker in (b'M21 RAM FAT12 MOUNT AND FILES PASS (VOLATILE)',",
          "for marker in (b'M22 FAT LAUNCHER: MSGDEMO.EXE OPEN, ZERO PREBOUND WINDOWS/HWND PASS',\n"
          "       b'USERMSG GUEST CREATED WINDOW, PAINTED PIXEL 332211, BLOCKED GETMESSAGE PASS',\n"
          "       b'M22 TEST INPUT: SYNTHETIC VK_A (NOT USB HARDWARE)',\n"
          "       b'USERMSG ORIGINAL NE: 11 GUEST CALLBACKS, WM_CHAR a, EXIT 77 PASS',\n"
          "       b'M22 FAT LAUNCHER: CLOSE, GUEST RESOURCES RELEASED PASS',b'M21 RAM FAT12 MOUNT AND FILES PASS (VOLATILE)',")
    patch(script,"print('PASS two original NE programs from RAM FAT, 180 x86 instructions and 28 native registered API calls',flush=True)",
          "req(desktop.getpixel((160+2*(181+3),315+2*(45+6)))==(0x33,0x22,0x11),'guest SetPixel missing from GOP snapshot')\n"
          "   req(desktop.getpixel((160+2*(181+6),315+2*(45+3)))==(0,0,0),'guest rectangle border missing')\n"
          "   req(desktop.getpixel((160+2*(181+9),315+2*(45+6)))==(255,255,255),'guest rectangle fill missing')\n"
          "   print('PASS third original NE through FAT launcher: user-created HWND, guest WndProc, WM_PAINT, wait/wake, destruction and exit',flush=True)")
if __name__=='__main__':main(*map(Path,sys.argv[1:]))
