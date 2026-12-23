"""Small port-specific changes on a pinned, unmodified upstream source file."""
from pathlib import Path
import re,sys,hashlib,struct,zlib

def patch(source,dst):
    h=Path(source).read_text(encoding='utf-8')
    raw=bytearray()
    for name,count in [('finesine',10240),('finetangent',4096),('tantoangle',2049)]:
        m=re.search(r'\n(\w+ '+name+r'\[\d+\])\s*=\s*\{([^}]+)\};',h)
        values=list(map(int,re.findall(r'-?\d+',m.group(2))))
        raw+=struct.pack('<%di'%count,*values)
        h=h[:m.start()]+'\n'+m.group(1)+';'+h[m.end():]
    Path(dst).with_name('tables.bin').write_bytes(raw+b'\xff'*(-len(raw)%4096))
    h+='\n#define TABLE_CRC 0x%08xu\n'%zlib.crc32(raw)
    def edit(a,b):
        nonlocal h
        if h.count(a)!=1: raise RuntimeError('Source changed near '+a)
        h=h.replace(a,b)
    # The indexed framebuffer is already available. Skip RGBA scratch buffers.
    edit('screen_buffer = doom_malloc(SCREENWIDTH * SCREENHEIGHT);','screen_buffer = 0;')
    edit('final_screen_buffer = doom_malloc(SCREENWIDTH * SCREENHEIGHT * 4);','final_screen_buffer = 0;')
    edit('int mb_used = 6 * (sizeof(void*) / 4);','int mb_used = 3;')
    # Hook original sound events into a small read-only mixer.
    table=h.split('sfxinfo_t S_sfx[] =',1)[1].split('};',1)[0]
    sounds=re.findall(r'\{\s*"([a-zA-Z0-9_]+)"',table)
    assert sounds[:3]==['none','pistol','shotgn'] and len(sounds)>100
    names=','.join('"DS'+s.upper()+'"' for s in sounds)
    callback='static const char names[][9]={'+names+'};\n    if(sfx_id>0 && sfx_id<NUMSFX) game_sound(names[sfx_id]);'
    for name in ['I_InitSound','S_Init','S_Start','S_StartSound','S_StopSound','S_UpdateSounds',
                 'S_PauseSound','S_ResumeSound','S_StartMusic','S_ChangeMusic','S_StopMusic']:
        h,n=re.subn(r'(?m)^void '+name+r'\([^;\n]*\)\s*\{',r'\g<0>\n    return;',h)
        assert n==1,name
    edit('void S_StartSound(void* origin, int sfx_id)\n{\n    return;',
         'void S_StartSound(void* origin, int sfx_id)\n{\n    '+callback+'\n    return;')
    edit('if (gamestate != wipegamestate)\n    {\n        wipe = true;',
         'if (0)\n    {\n        wipe = true;')
    edit('starttime = I_GetTime();','starttime = I_GetTime();\n    if (timingdemo) demo_start();')
    a=h.index('        //I_Error("Error: timed %i gametics')
    b=h.index('    }\n\n    if (demoplayback)',a)
    h=h[:a]+'''        timingdemo = false;
        demo_end(gametic, endtime - starttime);
'''+h[b:]
    # Guard against writes through read-only file hooks and unavailable save slots.
    for name in ['M_SaveGame','M_LoadGame','M_QuickSave','M_QuickLoad']:
        h=re.sub(r'(?m)^void '+name+r'\([^;\n]*\)\s*\{',r'\g<0>\n    return;',h)
    # This build only accepts the checksum-verified 1.9 shareware IWAD.
    # No filesystem scan, command line selection, custom PWADs or network.
    a=h.index('void D_DoomMain(void)\n{')
    b=h.index('\n}',a)
    h=h[:a]+'''void D_DoomMain(void)
{
    gamemode=shareware;
    doom_strcpy(basedefault,"./.doomrc");
    D_AddFile("./doom1.wad");
    modifiedgame=false;
    startskill=sk_medium; startepisode=startmap=1;
    autostart=false;
    V_Init(); M_LoadDefaults(); Z_Init(); W_InitMultipleFiles(wadfiles);
    M_Init(); R_Init(); P_Init(); I_Init(); D_CheckNetGame();
    HU_Init(); ST_Init(); D_StartTitle(); I_InitGraphics();
'''+h[b:]
    # D_DoomLoop already samples each local tic. Avoid advancing maketic
    # a second time in the renderer's network polling calls.
    edit('if (singletics)\n        {\n            I_StartTic();',
         'if (1)\n        {\n            I_StartTic();')
    edit('void NetUpdate(void)\n{','void NetUpdate(void)\n{\n    return;')
    edit('if (netgame)\n        D_ArbitrateNetStart();','if (netgame) game_abort(-9);')
    # Save code flash for DMA and the audio mixer. The port keeps error_buf
    # and failure codes, dropping static upstream banner/progress messages.
    h=re.sub(r'(?m)^([ \t]*)doom_print\("(?:[^"\\\n]|\\.)*"\);',r'\1(void)0;',h)
    # Engine lives in a dedicated translation unit.
    Path(dst).write_text(h,encoding='utf-8')
if __name__=='__main__': patch(sys.argv[1],sys.argv[2])
