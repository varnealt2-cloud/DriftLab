"""Offline test of the compiled x64 PE with mocked Win32 I/O. No real input or host OS changes."""
import math, struct, sys, html
from pathlib import Path
if not __debug__: raise RuntimeError("Run without Python optimization to enable checks")
import pefile
from unicorn import Uc, UC_ARCH_X86, UC_MODE_64, UC_HOOK_CODE
from unicorn.x86_const import *
pe=pefile.PE('DriftLab.exe')
cpu=Uc(UC_ARCH_X86, UC_MODE_64)
wr,rd,reg,setreg=cpu.mem_write,cpu.mem_read,cpu.reg_read,cpu.reg_write
def pack(f,*a):return struct.pack('<'+f,*a)
def get64(a):return struct.unpack('<Q',rd(a,8))[0]
def string(p,w=False):
    buf=bytearray()
    n=1+int(w)
    while any(v:=rd(p,n)):
        buf.extend(v);p+=n
        assert len(buf)<2048
    return buf.decode('utf-16le' if w else 'ascii')
def send(p,s,w=False):
    wr(p,(s+'\0').encode('utf-16le' if w else 'ascii'))
base=pe.OPTIONAL_HEADER.ImageBase
cpu.mem_map(base,pe.OPTIONAL_HEADER.SizeOfImage)
cpu.mem_write(base,pe.get_memory_mapped_image())
cpu.mem_map(0x100000,0x200000)
sp=0x2fff08
traps=0x200000
api={}
stop=traps-32
for dll in pe.DIRECTORY_ENTRY_IMPORT:
    assert dll.dll.upper() in (b'KERNEL32.DLL',b'USER32.DLL',b'GDI32.DLL',b'HID.DLL',b'SETUPAPI.DLL',b'COMDLG32.DLL',b'CFGMGR32.DLL',b'SHELL32.DLL',b'ADVAPI32.DLL')
    for item in dll.imports:
        a=traps+16*len(api);api[a]=item.name.decode()
        wr(item.address,pack('Q',a));wr(a,b'\xc3')
params=(UC_X86_REG_RCX,UC_X86_REG_RDX,UC_X86_REG_R8,UC_X86_REG_R9)
import os
zoom=int(os.getenv("DRIFTLAB_SCALE","100"))/100
width,height=round(1024*zoom),round(700*zoom)
animations=int(os.getenv("DRIFTLAB_ANIM","1"))
fontdir=os.getenv("DRIFTLAB_FONTS")
boxes=[];paints=0;created=0;destroyed=0;blits=0
if fontdir:
    from fontTools.ttLib import TTFont
    metrics={}
    for w,face in ((400,"regular"),(600,"semibold")):
        tt=TTFont(Path(fontdir)/(face+".woff2"))
        assert tt["name"].getDebugName(1).startswith("Segoe UI")
        units=tt["head"].unitsPerEm
        metrics[w]={chr(k):tt["hmtx"][v][0]/units for k,v in tt.getBestCmap().items()}
def extent(label):
    if not fontdir:return int(len(label)*font*.5)
    return round(sum(metrics[weight][c] for c in label)*font*2)/2
files={}
fonts={}
frames=[]
labels=[]
now=0
packet=b''
# Mock OP1 8K v2 (USB 3367:1978): stored settings in the Windows feature-report layout.
MOUSE_PATH='\\\\?\\HID#VID_3367&PID_1978&MI_00#7&1a2b3c&0&0000#{378de44c-56ef-11d1-bc8c-00a0c91405dd}'
VENDOR_PATH='\\\\?\\hid#vid_3367&pid_1978&mi_01&col02#7&2b3c4d&0&0001#{4d1e55b2-f16f-11cf-88cb-001111000030}'
KEYBOARD_PATH='\\\\?\\hid#vid_046d&pid_c31c&mi_00#7&9&0&0000#{4d1e55b2-f16f-11cf-88cb-001111000030}'
config=bytearray(1041);config[0]=0xa0;config[1]=1;config[21]=1;config[25]=3;config[28]=1;config[30]=2
config[52:54]=(1600).to_bytes(2,'little');config[54:56]=(1600).to_bytes(2,'little');config[128]=0xfd
firmware=bytearray(1041);firmware[0]=0xa1;firmware[1]=1;firmware[17]=0x10;firmware[18]=0x01
match_container=True;report_id=0xa1
hidops=[];lastop=None;interfaces=[KEYBOARD_PATH,VENDOR_PATH];opened=None
# Mock Raw Accel folder, writer.exe and Startup folder.
import json
RA_DIR='C:\\RawAccel\\';RA_SETTINGS=RA_DIR+'settings.json';RA_WRITER=RA_DIR+'writer.exe'
STARTUP='C:\\Users\\me\\AppData\\Roaming\\Microsoft\\Windows\\Start Menu\\Programs\\Startup\\DriftLab Raw Accel.cmd'
INSTANCE='HID\\VID_3367&PID_1978&MI_00\\7&1A2B3C&0&0000'
writer_wait=0;fail_temp=False
writer_exit=0;writer_runs=[];prompts=[];pick=None
boot=os.getenv("DRIFTLAB_BOOT","")
PROMPTS=('Cannot open a second copy.',) if boot=='second' else ('Stop this test?',)
pens={};penc=('#000000',1);scale=2.0;opened_urls=[]
# Mock HKEY_CURRENT_USER.
registry={}
RUN='Software\\Microsoft\\Windows\\CurrentVersion\\Run'
APPROVED='Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\StartupApproved\\Run'
RUN_NAME='DriftLab Raw Accel'
RUN_CMD='"C:\\RawAccel\\writer.exe" "C:\\RawAccel\\settings.json"'
extra=b''
seq=0
def color(v):return '#'+v.to_bytes(8,'little')[:3].hex()
def rect(p):return struct.unpack('<4i',rd(p,16))
def s32(x):x&=0xffffffff;return x-(1<<32) if x>>31 else x
def mock(cpu,addr,size,_):
    global proc,now,extra,seq,handle,pos,counter,textcol,brush,pen,font,oldpos,exited,lastop,opened,writer_exit,penc,scale,weight
    global created,destroyed,blits
    name=api[addr];a,b,c,d=[reg(i) for i in params]
    stack=reg(UC_X86_REG_RSP)
    v=1
    if name=='RegisterClassW':proc=get64(a+8)
    elif name=='GetDriveTypeW':v=3
    elif name=='GetLastError':v=183 if boot=='second' else 0
    elif name=='RegisterRawInputDevices':
        if a and rd(a+4,4)==pack('I',1):assert get64(a+8)==0 and closing
        else:assert get64(a+8)==1 and rd(a+4,4)==pack('I',0x2000)
    elif name=='GetModuleFileNameW':
        s='C:\\test\\DriftLab.exe';send(b,s,True);v=len(s)
    elif name=='DrawTextW':
        assert string(b,True)==RA_SETTINGS
        rect_=rect(d)
        assert rect_==(48,176,976,204)
    elif name=='GetClientRect':wr(b,pack('4i',0,0,width,height))
    elif name=='AdjustWindowRectExForDpi':assert get64(stack+40)&0xffffffff==round(96*zoom)
    elif name=='GetDpiForSystem':v=round(96*zoom)
    elif name=='SetWindowPos':assert (c,d,get64(stack+40)&0xffffffff,get64(stack+48)&0xffffffff)==(10,15,width,height)
    elif name=='SetGraphicsMode':assert b==2
    elif name=='SetStretchBltMode':assert b==4
    elif name=='StretchBlt':
        assert d==width and get64(stack+40)&0xffffffff==height
        assert get64(stack+72)&0xffffffff==2048 and get64(stack+80)&0xffffffff==1400
        blits+=1
    elif name=='SetTimer':
        if b==2:assert animations
    elif name=='DeleteObject':
        if a in pens:destroyed+=1
    elif name=='QueryPerformanceFrequency':wr(a,pack('Q',1000000))
    elif name=='QueryPerformanceCounter':wr(a,pack('Q',now))
    elif name=='GetMessageW':v=0
    elif name=='ExitProcess':
        assert a==0;exited=True;cpu.emu_stop()
    elif name=='MessageBoxW':
        msg=string(b,True);assert msg.startswith(PROMPTS),msg
        prompts.append(msg);v=6
    elif name.startswith('lstrlen'):v=len(string(a,name[-1]=='W'))
    elif name in ('lstrcpyW','lstrcpyA','lstrcpynA'):
        w=name[-1]=='W';send(a,string(b,w),w);v=a
    elif name=='lstrcatW':send(a,string(a,True)+string(b,True),True);v=a
    elif name=='lstrcmpA':v=(string(a)>string(b))-(string(a)<string(b))
    elif name=='lstrcmpiW':x,y=string(a,True).lower(),string(b,True).lower();v=(x>y)-(x<y)
    elif name=='GetLocalTime':
        seq+=1;wr(a,pack('8H',2026,12,6,19,10,15,seq,123))
    elif name=='CreateFileW' and string(a,True).startswith('\\\\?\\'):
        opened=string(a,True)
        assert opened in (MOUSE_PATH,VENDOR_PATH,KEYBOARD_PATH),opened
        assert b in (0,0xC0000000),hex(b)  # name query, or read/write on HID
        v=50 if opened==MOUSE_PATH else 51 if opened==VENDOR_PATH else 52
    elif name=='GetRawInputDeviceInfoW':
        assert b==0x20000007 and a==20,(a,hex(b))
        send(c,MOUSE_PATH,True);v=len(MOUSE_PATH)
    elif name in ('HidD_GetManufacturerString','HidD_GetProductString'):
        assert a==50;send(b,'Endgame Gear' if 'Manu' in name else 'OP1 8k v2',True)
    elif name=='HidD_GetHidGuid':wr(a,bytes(range(16)))
    elif name=='SetupDiGetClassDevsW':assert c==0 and d==0x12;v=60
    elif name=='SetupDiEnumDeviceInterfaces':
        assert a==60 and b==0
        v=int(d<len(interfaces));globals()['enum_index']=d
    elif name=='SetupDiGetDeviceInterfaceDetailW':
        assert struct.unpack('<I',rd(c,4))[0]==8
        send(c+4,interfaces[globals()['enum_index']],True)
        wr(get64(stack+48)+20,pack('I',2+globals()['enum_index']))
    elif name=='SetupDiDestroyDeviceInfoList':assert a==60
    elif name=='HidD_GetPreparsedData':wr(b,pack('Q',0x1234 if a==51 else 0x5678))
    elif name=='HidP_GetCaps':
        assert a in (0x1234,0x5678)
        wr(b,pack('5H',2,0xff01,0,0,1041) if a==0x1234 else pack('5H',6,1,9,2,0))
        v=0x00110000
        if a==0x1234:wr(b+60,pack('H',1))
    elif name=='HidP_GetValueCaps':
        assert a==2 and d==0x1234
        wr(b+2,bytes([report_id]));v=0x110000
    elif name=='CM_Locate_DevNodeW':
        assert string(b,True)==INSTANCE;wr(a,pack('I',1));v=0
    elif name=='CM_Get_DevNode_PropertyW':
        wr(c,pack('I',13));wr(d,bytes([1 if a==1 or (a==3 and match_container) else 2])*16);v=0
    elif name=='HidD_FreePreparsedData':pass
    elif name=='HidD_SetFeature':
        data=bytes(rd(b,c));assert a==51 and c==1041 and data[0]==0xa1
        # Read-only by construction: only LOAD (0x12) and FIRMWARE (0x02) may ever be sent.
        assert data[1] in (0x12,0x02) and not any(data[2:]),data[:16].hex()
        hidops.append(data[1]);lastop=data[1]
    elif name=='HidD_GetFeature':
        assert a==51 and c==1041
        rid=rd(b,1)[0];assert rid in (0xa0,0xa1)
        out=bytearray(config if lastop==0x12 else firmware);out[0]=rid;wr(b,bytes(out))
    elif name=='Sleep':pass
    elif name=='SystemParametersInfoW':
        if a==0x70:wr(c,pack('i',10))
        elif a==0x03:wr(c,pack('3i',6,10,0))
        elif a==0x1042:wr(c,pack('i',animations))
        elif a==0x30:wr(c,pack('4i',0,0,3840,2160))
    elif name=='CreateFileW':
        path=string(a,True);disp=struct.unpack('<I',rd(stack+40,4))[0]
        assert path.startswith(('C:\\test\\DriftLab-data\\',RA_DIR,STARTUP[:30])),path
        if fail_temp and path.endswith('.driftlab-new'):v=-1
        elif b==0x40000000:
            if disp==1:assert path not in files
            handle=path;pos=0;files[handle]=bytearray();v=17
        elif path in files:handle=path;pos=0;v=17
        else:v=-1
    elif name=='GetFileAttributesW':v=0x80 if string(a,True) in files else 0xFFFFFFFF
    elif name=='MoveFileExW':
        src,dst=string(a,True),string(b,True);assert src in files and c==9;files[dst]=files.pop(src)  # REPLACE_EXISTING|WRITE_THROUGH
    elif name=='CopyFileW':
        src,dst=string(a,True),string(b,True)
        if c and dst in files:v=0
        else:files[dst]=bytearray(files[src])
    elif name=='DeleteFileW':files.pop(string(a,True),None)
    elif name=='GetEnvironmentVariableW':
        assert string(a,True)=='APPDATA';val='C:\\Users\\me\\AppData\\Roaming';send(b,val,True);v=len(val)
    elif name=='GetOpenFileNameW':
        if pick:send(get64(a+48),pick,True)
        else:v=0
    elif name=='CM_Get_Device_Interface_PropertyW':
        assert string(a,True)==MOUSE_PATH and rd(b,16)==bytes.fromhex('c84fc3784a10ca4a9ea4524d52996e57')
        wr(c,pack('I',18));size=get64(stack+40);send(d,INSTANCE,True);wr(size,pack('I',2*len(INSTANCE)+2));v=0
    elif name=='CreateProcessW':
        assert string(a,True)==RA_WRITER and string(get64(stack+64),True)==RA_DIR
        cmd=string(b,True);assert cmd=='"'+RA_WRITER+'" "'+RA_SETTINGS+'"',cmd
        doc=json.loads(bytes(files[RA_SETTINGS]).decode('utf-8-sig'))   # what writer.exe would parse
        assert all(p['Degrees of angle snapping']==0 for p in doc['profiles'])
        writer_runs.append(doc);wr(get64(stack+80),pack('QQII',90,91,1,1))
    elif name=='WaitForSingleObject':v=writer_wait
    elif name=='GetExitCodeProcess':wr(b,pack('I',writer_exit))
    elif name=='WideCharToMultiByte':
        t=string(c,True).encode('ascii');dst=get64(stack+40);wr(dst,t+b'\0')
        lossy=get64(stack+64)
        if lossy:wr(lossy,pack('i',0))
        v=len(t)+1
    elif name=='lstrcatA':send(a,string(a)+string(b));v=a
    elif name=='WriteFile':
        files[handle].extend(rd(b,c));wr(d,pack('I',c))
    elif name=='ReadFile':
        chunk=bytes(files[handle][pos:pos+c]);wr(b,chunk);pos+=len(chunk);wr(d,pack('I',len(chunk)))
    elif name=='FindFirstFileW':
        counter=iter([f.split('\\')[-1] for f in files if f.endswith('.dl1')])
        send(b+44,next(counter),True)
    elif name=='FindNextFileW':
        item=next(counter,None)
        if item:send(b+44,item,True)
        else:v=0
    elif name=='GetRawInputData':
        assert c%8==0 and get64(stack+40)&0xffffffff==24
        assert b==0x10000003
        wr(c,packet);wr(d,pack('I',len(packet)));v=len(packet)
    elif name=='GetRawInputBuffer':
        assert a%8==0 and c==24
        if extra:wr(a,extra)
        v=len(extra)//48;extra=b''
    elif name=='CreateFontW':
        v=100+len(fonts);fonts[v]=((-(a&0xffffffff))%2**32,struct.unpack('<I',rd(stack+40,4))[0])
    elif name=='ExtCreatePen':
        created+=1;v=500+len(pens);pens[v]=(color(struct.unpack('<I',rd(c+4,4))[0]),b)
    elif name=='SelectObject':
        if b in fonts:font,weight=fonts[b]
        if b in pens:penc=pens[b]
    elif name=='SetWorldTransform':scale=struct.unpack('<f',rd(b,4))[0]
    elif name=='SetTextColor':textcol=color(b)
    elif name=='SetDCBrushColor':brush=color(b)
    elif name=='GetTextExtentPoint32W':wr(d,pack('ii',round(extent(string(b,True))),font))
    elif name=='FillRect':
        x,y,u,w=rect(b)
        frames.append(f'<rect x="{x}" y="{y}" width="{u-x}" height="{w-y}" fill="{brush}"/>')
    elif name=='RoundRect':
        k=scale/2;l,t,r_=s32(b)*k,s32(c)*k,s32(d)*k;bt=s32(get64(stack+40))*k;rad=s32(get64(stack+48))*k/2
        frames.append(f'<rect x="{l}" y="{t}" width="{r_-l}" height="{bt-t}" rx="{rad}" fill="{brush}"/>')
    elif name=='Ellipse':
        k=scale/2;l,t,r_=s32(b)*k,s32(c)*k,s32(d)*k;bt=s32(get64(stack+40))*k
        frames.append(f'<ellipse cx="{(l+r_)/2}" cy="{(t+bt)/2}" rx="{(r_-l)/2}" ry="{(bt-t)/2}" fill="{brush}"/>')
    elif name=='MoveToEx':k=scale/2;oldpos=(s32(b)*k,s32(c)*k)
    elif name=='LineTo':
        k=scale/2;x,y=oldpos;nx,ny=s32(b)*k,s32(c)*k
        frames.append(f'<path d="M{x},{y}L{nx},{ny}" stroke="{penc[0]}" stroke-width="{penc[1]*k}" stroke-linecap="round"/>');oldpos=(nx,ny)
    elif name=='TextOutW':
        n=struct.unpack('<I',rd(stack+40,4))[0];t=bytes(rd(d,2*n)).decode('utf-16le');labels.append(t)
        if fontdir and t:
            box=(b,c,b+extent(t),c+font*1.25)
            assert box[2]<=1024 and box[3]<=700,(box,t)
            for other,label in boxes:
                assert min(box[2],other[2])<=max(box[0],other[0]) or min(box[3],other[3])<=max(box[1],other[1]),(t,label,box,other)
            boxes.append((box,t))
        frames.append(f'<text x="{b}" y="{c+font*.8}" fill="{textcol}" font-size="{font}" font-family="Segoe UI, Liberation Sans, sans-serif" font-weight="{weight}">{html.escape(t)}</text>')
    elif name=='ShellExecuteW':opened_urls.append(string(c,True));v=42
    elif name=='RegSetKeyValueW':
        assert a&0xffffffff==0x80000001 and d==1   # HKEY_CURRENT_USER, REG_SZ
        data=get64(stack+40);cb=struct.unpack('<I',rd(stack+48,4))[0]
        txt=bytes(rd(data,cb)).decode('utf-16le');assert txt.endswith('\0');registry[(string(b,True),string(c,True))]=txt[:-1];v=0
    elif name=='RegGetValueW':
        assert a&0xffffffff==0x80000001
        k=(string(b,True),string(c,True));buf=get64(stack+48);size=get64(stack+56)
        if k not in registry:v=2
        else:
            val=registry[k];raw_=val if isinstance(val,bytes) else (val+'\0').encode('utf-16le')
            assert len(raw_)<=struct.unpack('<I',rd(size,4))[0]
            wr(buf,raw_);wr(size,pack('I',len(raw_)));v=0
    elif name=='RegDeleteKeyValueW':
        assert a&0xffffffff==0x80000001
        v=0 if registry.pop((string(b,True),string(c,True)),None) is not None else 2
    setreg(UC_X86_REG_RAX,v&((1<<64)-1))
cpu.hook_add(UC_HOOK_CODE,mock,begin=traps,end=traps+16*len(api))
def call(addr,*args):
    for p,v in zip(params,args):setreg(p,v)
    setreg(UC_X86_REG_RSP,sp);wr(sp,pack('Q',stop))
    cpu.emu_start(addr,stop,timeout=20000000)
    assert addr==base+pe.OPTIONAL_HEADER.AddressOfEntryPoint or reg(UC_X86_REG_RIP)==stop
def msg(code,k=0,l=0):call(proc,1,code,k,l)
def key(k):msg(256,k)
def paint(name,expect):
    global paints
    frames.clear();labels.clear();boxes.clear();msg(15);paints+=1
    assert created==destroyed and blits==paints,(name,created,destroyed,blits,paints)
    assert any(expect in l for l in labels),labels
    if '--svg' in sys.argv:
        Path(name+'.svg').write_text('<svg xmlns="http://www.w3.org/2000/svg" width="1024" height="700">'+'\n'.join(frames)+'</svg>')
def mouse(x,y):
    pos=round(x*zoom)+(round(y*zoom)<<16)
    msg(513,1,pos);msg(514,0,pos)
def tick():
    global now
    now+=100000;msg(0x113,1)
def raw(dx,dy,device=20):
    return pack('IIQQHHIIiiI',0,48,device,0,0,0,0,0,dx,dy,0)
def sweep(i,slope):
    global extra,packet,now
    q=[0,1,3,2,2,3,1,0,1,0,2,3,3,2,0,1,0,2,1,3,3,1,2,0][i]
    direction=1 if q%2==0 else -1
    key(32)
    for k in range(21):
        now+=50000 if q<2 else 20000
        y=round(direction*50*(k+1)*slope)-round(direction*50*k*slope)
        packet=raw(direction*30,y);extra=raw(direction*20,0)
        msg(255)
    msg(257,32)
def settle(n=10):
    for _ in range(n):tick()
def joined():return ' | '.join(labels)
import re
if boot and boot!='second':
    hint=RA_SETTINGS.encode('utf-16le')
    files[RA_SETTINGS]=bytearray(Path(__file__).with_name('fixtures').joinpath('settings.json').read_bytes())
    files[RA_WRITER]=bytearray(b'MZ')
    files[RA_SETTINGS+'.driftlab-original']=files[RA_SETTINGS].copy()
    registry[(RUN,RUN_NAME)]=RUN_CMD
    if boot=='odd':hint+=b'x'
    elif boot=='trailing':hint+=bytes(4)
    elif boot=='network':hint=r'\\server\share\settings.json'.encode('utf-16le')
    elif boot=='oversize':hint+=bytes(700)
    elif boot=='missing':del registry[(RUN,RUN_NAME)]
    elif boot=='disabled':registry[(APPROVED,RUN_NAME)]=bytes([3])+bytes(11)
    else:assert boot=='linked'
    files['C:\\test\\DriftLab-data\\rawaccel-link.txt']=bytearray(hint)
    initial=dict(registry)
call(base+pe.OPTIONAL_HEADER.AddressOfEntryPoint)
assert exited
if boot:
    if boot=='second':assert len(prompts)==1 and not files and not writer_runs
    else:
        paint('startup',{'linked':'your fix loads at every sign-in','disabled':'turned off in Task Manager','missing':'Sign-in is off'}.get(boot,'Cannot verify sign-in'))
        key(ord('A'));settle();key(ord('U'));key(ord('S'));key(ord('L'));key(13)
        assert not writer_runs and initial==registry and not pick
    print('PASS - startup',boot)
    sys.exit(0)
paint('start','Find out if your sideways swipe drifts')
assert 'Move your mouse over this window' in labels and not hidops
# Move the mouse at 8000 reports per second for 0.6 s.
for k in range(6):
    packet=raw(3,0);extra=raw(3,0)*799;msg(255);tick()
paint('detected','Endgame Gear OP1 8K v2')
for want in ('8000 Hz  \xb7  1600 DPI  \xb7  sensor angle -3\xb0','Read from the mouse. Nothing was changed.','Raw Accel found'):
    assert (want in labels)==(want!='Raw Accel found'),(want,labels)
assert hidops==[0x12,0x02],hidops
assert not any(ch.isdigit() for ch in 'DriftLab') and 'DriftLab' in labels
print('PASS - start screen: auto-detects OP1 8K v2 (8000 Hz, 1600 DPI, sensor angle -3), read-only HID requests, app name only.')

# Test: focus loss, second device, 24 swipes.
key(13);paint('test','Swipe right')
assert 'Swipe 1 of 24' in labels and 'Slowly, about one second' in labels and 'Space' in labels
key(32);msg(8);paint('focus','The window lost focus')
key(32);packet=raw(10,0);extra=raw(2,0,77);msg(255);msg(257,32)
paint('multiple','Another device')
for i in range(24):sweep(i,.07+.002*(i%3))
settle();paint('result','Your swipe tilts')
m=re.search(r'Your swipe tilts (\d+\.\d\d)\xb0 down to the right',joined());assert m,labels
assert 'Fix it' in labels and 'Details' in labels and 'Enter' in labels
assert len(files)==3 and all(f.startswith('C:\\test\\DriftLab-data\\') for f in files)
print('PASS - test flow: focus loss and second device rejected, 24 swipes, plain-language result "tilts %s\xb0 down to the right", saved without a dialog.'%m.group(1))
key(ord('D'));settle();paint('details','Details')
key(ord('T'));paint('tips','Tips')
key(27);paint('details-back','Details');key(27);paint('result-back','Your swipe tilts')

# Fix: not linked -> download page -> find Raw Accel.
fixture=Path(__file__).with_name('fixtures').joinpath('settings.json').read_bytes()
files[RA_SETTINGS]=bytearray(fixture);files[RA_WRITER]=bytearray(b'MZ')
key(13);paint('fix-setup','Set up Raw Accel once')
mouse(840,216);assert opened_urls==['https://github.com/RawAccelOfficial/rawaccel/releases/latest'],opened_urls
key(13);assert not any('rawaccel-link' in f for f in files)   # Enter right after the screen opened is ignored
pick=RA_SETTINGS;settle(5);key(13);settle();paint('fix','Level it with a')
turn=float(re.search(r'Level it with a (\d+\.\d\d)\xb0 turn',joined()).group(1))
meta=re.search(r'Raw Accel profile op1 "8k" \?  \xb7  -1\.50\xb0 now  \xb7  (-\d+\.\d\d)\xb0 after',joined());assert meta,labels
target=float(meta.group(1))
phi=-float(m.group(1));expect=-1.5+math.degrees(math.atan(math.tan(math.radians(phi))/1.25))
assert abs(target-expect)<.011 and abs(turn-abs(target+1.5))<.011,(turn,target,expect)
assert "Raw Accel's angle snapping is on. Apply turns it off" in labels
TGT='%.2f'%target
msg(514,0,round(70*zoom)+(round(560*zoom)<<16))
assert not writer_runs
writer_exit=1;key(13);paint('refused','writer.exe refused the settings')
assert bytes(files[RA_SETTINGS])==fixture and bytes(files[RA_SETTINGS+'.driftlab-original'])==fixture
files[STARTUP]=bytearray(b'@start "" "old"\r\n')   # script left by an earlier build
writer_exit=0;key(13);settle();paint('applied','Applied. Now check it')
assert 'Applied. It also loads every time you sign in.' in labels
assert registry[(RUN,RUN_NAME)]==RUN_CMD and STARTUP not in files
doc=writer_runs[-1]
assert doc['profiles'][1]['Degrees of rotation']==float(TGT) and doc['profiles'][1]['Degrees of angle snapping']==0
assert doc['profiles'][0]==json.loads(fixture)['profiles'][0] and doc['devices']==json.loads(fixture)['devices']
pair='"Degrees of rotation": %s,\n      "Degrees of angle snapping": 0.0,'
new=bytes(files[RA_SETTINGS]).decode()
assert new.count(pair%TGT.rstrip('0'))==1 and new.replace(pair%TGT.rstrip('0'),(pair%'-1.5').replace('0.0,','2.0,'))==fixture.decode()
assert bytes(files[RA_SETTINGS+'.driftlab-original'])==fixture and not prompts
print('PASS - fix: download page, Find Raw Accel, -1.50 + atan(tan(%.2f)/1.25) = %s, snapping off, refused write left the file byte-exact, applied with no dialog, only two numbers changed, sign-in entry set, old script removed.'%(phi,TGT))

# Check: Enter starts the check run; a level run says the fix stays on.
runs_before=len(writer_runs)
key(13);paint('check','Swipe right');assert 'Check' in labels
for i in range(24):sweep(i,0)
settle();paint('level','The fix stays on, also after a restart')
assert 'Your swipe is level' in labels and 'Done' in labels and len(writer_runs)==runs_before
key(13);paint('done','Find out if your sideways swipe drifts')
assert any('your fix loads at every sign-in' in l for l in labels),labels
print('PASS - check: Enter runs the check, level result, the fix already loads at sign-in, Done returns to start.')

# Turned off in Task Manager's startup apps: warned on start, Repair turns it back on.
registry[(APPROVED,RUN_NAME)]=bytes([3,0,0,0,0,0,0,0,0,0,0,0])
paint('disabled','turned off in Task Manager')
w=round(sum(metrics[400][c] for c in 'Raw Accel settings')*15) if fontdir else int(len('Raw Accel settings')*15*.5);mouse(976-w+4,656);paint('manage-disabled',"is off in Task Manager's startup apps")
assert 'Repair' in labels
key(ord('S'));paint('repaired','Your fix now loads every time you sign in.')
assert (APPROVED,RUN_NAME) not in registry and registry[(RUN,RUN_NAME)]==RUN_CMD
# Raw Accel moved: the entry points to an old place.
registry[(RUN,RUN_NAME)]='"D:\\Old\\writer.exe" "D:\\Old\\settings.json"'
key(27);paint('moved','Raw Accel moved, so your fix will not load at restart')
mouse(976-w+4,656);key(ord('S'));assert registry[(RUN,RUN_NAME)]==RUN_CMD
paint('manage','loads at every sign-in')
print('PASS - health check: entry turned off in Task Manager and entry pointing to a moved Raw Accel are both detected on start and fixed by Repair.')

# Stop loading, then Undo: original file back and no sign-in entry left.
key(ord('S'));assert (RUN,RUN_NAME) not in registry;paint('stopped','does not load at sign-in')
key(ord('S'));assert registry[(RUN,RUN_NAME)]==RUN_CMD
key(ord('U'));paint('undone','Your original Raw Accel settings are back.')
restored=fixture.replace(b'"Degrees of angle snapping": 2.0',b'"Degrees of angle snapping": 0.0')
assert restored!=fixture and bytes(files[RA_SETTINGS])==restored
assert bytes(files[RA_SETTINGS+'.driftlab-original'])==fixture
assert len(writer_runs)==runs_before+1 and writer_runs[-1]==json.loads(restored) and not registry
assert all(p['Degrees of angle snapping']==0 for run in writer_runs for p in run['profiles'])
assert any(bytes(b)==b'@start "" "old"\r\n' for b in files.values())
key(27);paint('start-again','Find out if your sideways swipe drifts')
print('PASS - Raw Accel settings: stop and restart loading at sign-in; Undo kept the backup byte-exact, loaded all original settings except snapping and removed every registry entry.')

# 8 kHz bursts: 80 groups of 100 reports per slow swipe, exact counts in the CSV.
config[128]=0xfe   # the user changed Sensor Angle Tuning to -2 meanwhile
key(13)
orders=[0,1,3,2,2,3,1,0,1,0,2,3,3,2,0,1,0,2,1,3,3,1,2,0]
for i,q in enumerate(orders):
    key(32)
    for j in range(80 if q<2 else 40):
        now+=12500
        packet=raw((-1 if q%2 else 1)*(1 if q<2 else 2),0)
        extra=packet*99
        msg(255)
    msg(257,32)
settle();paint('bursts','Your swipe is level')
csv=sorted(n for n in files if n.endswith('.csv'))[-1];rows=files[csv].decode().splitlines()[1:]
assert len(rows)==144000
offset=0
for trial,q in enumerate(orders):
    n=8000 if q<2 else 4000
    chunk=rows[offset:offset+n];offset+=n
    assert all(int(row.split(',')[0])==trial+1 for row in chunk)
    assert sum(int(row.split(',')[4]) for row in chunk)==(-8000 if q%2 else 8000)
txt=files[csv[:-4]+'.txt'].decode()
assert 'sensor -2 deg' in txt and "Raw Accel  profile 'op1 \"8k\" ?'   rotation -1.50 deg at test" in txt,txt[:600]
print('PASS - 144,000 reports at 8 kHz, exact signed counts in the CSV; the new sensor angle (-2) and the Raw Accel turn were read again at Start and logged.')

# History: open a run, then check against it.
key(27);key(ord('H'));paint('history','History')
key(13);settle();paint('history-open','Your swipe')
key(27);key(ord('H'));key(ord('C'));paint('check-against','Check the fix')
assert 'Start check' in labels and 'Start over' in labels
bw=lambda t,k:int(len(t)*15*.5)+40+int(len(k)*13*.5)+12+10   # button width as drawn: label, padding, keycap
if fontdir:
    bw=lambda t,k:round(sum(metrics[600][c] for c in t)*15)+62+round(sum(metrics[400][c] for c in k)*13)
mouse(48+bw('Start check','Enter')+12+bw('History','H')+20+6,454);paint('start-over','Find out if your sideways swipe drifts')
print('PASS - history: open a saved run, check against it, Start over clears it.')

msg(0xfe,2,20);key(13);paint('unplug','Move the mouse')
packet=raw(1,0)[:24];msg(255);tick();paint('short','Move your mouse')
match_container=False;before=len(hidops);packet=raw(1,0);msg(255);tick()
assert len(hidops)==before
match_container=True;report_id=0xa2;key(ord('R'));assert len(hidops)==before
report_id=0xa1;config[26]=1;key(13);paint('snap','Turn off snapping')
config[26]=0;key(13);key(32);msg(255);msg(0x218,4);paint('sleep','PC slept')
packet=raw(2,0);msg(255);key(13);paint('immediate','Swipe right')
key(32);packet=raw(1,0,77);msg(255);msg(257,32);paint('wrong-first','Another device')
msg(0xfe,2,20);paint('removed','Mouse disconnected')
print('PASS - x64 alignment, short record, different container, wrong report ID, snapping, sleep, removal and fast Start')

# Corruption with a valid checksum must still fail the geometry checks.
hist=sorted(f for f in files if f.endswith('.dl1'))
good=files[hist[-1]]
files[hist[-1]]=good+b'x'
key(ord('H'));paint('trailing','Unreadable run')
def recheck(data):
    h=2166136261
    for b in data[:-4]:h=((h^b)*16777619)&0xffffffff
    data[-4:]=pack('I',h)
    return data
for offset,value in ((16,0.),(16,float('nan')),(40,-1.),(48,1e50)):
    bad=bytearray(good);bad[offset:offset+8]=pack('d',value)
    files[hist[-1]]=recheck(bad);key(13);paint('bad-data','could not be opened')
files[hist[-1]]=good
key(40);key(40);key(13);paint('archived','Saved runs are for comparison')
assert 'Fix it' not in labels
key(27);key(ord('A'));paint('keyboard-manage','Load settings now')
nrun=len(writer_runs)
key(ord('L'));paint('reload','Writer finished')
assert len(writer_runs)==nrun+1 and writer_runs[-1]==json.loads(restored)
registry[(RUN,RUN_NAME)]='unrelated value'
key(ord('S'));paint('foreign','Unexpected sign-in entry')
assert registry.pop((RUN,RUN_NAME))=='unrelated value'
registry[(RUN,RUN_NAME)]=RUN_CMD
registry[(APPROVED,RUN_NAME)]=bytes([9])*12
key(ord('S'));paint('unknown','unverified sign-in entry')
assert registry.pop((APPROVED,RUN_NAME))==bytes([9])*12
key(ord('S'));assert not registry
# A writer refusal on Undo must restore the exact pre-Undo file, including whitespace.
before_undo=restored+b'  '
files[RA_SETTINGS]=bytearray(before_undo);writer_exit=1
key(ord('U'));paint('undo-refusal','writer.exe refused')
assert bytes(files[RA_SETTINGS])==before_undo and not registry
writer_exit=0
backup=RA_SETTINGS+'.driftlab-original'
files[backup]=bytearray(b'{}');nrun=len(writer_runs)
key(ord('U'));paint('bad-backup','backup is invalid')
assert len(writer_runs)==nrun and bytes(files[RA_SETTINGS])==before_undo
files[backup]=bytearray(fixture)
fail_temp=True;key(ord('U'));paint('readonly','Cannot save')
assert len(writer_runs)==nrun and bytes(files[RA_SETTINGS])==before_undo
fail_temp=False;key(ord('U'))
assert bytes(files[RA_SETTINGS])==restored and bytes(files[backup])==fixture
print('PASS - history validation, no reapply from history, manual reload, foreign Run, unknown approval, failed Undo and read-only folder')

# Exercise invalid choices, including GUI preferences, without launching anything.
for pick in (r'..\settings.json',r'\\server\share\settings.json',r'C:\a"b\settings.json',r'C:\RawAccel\other.json','C:\\'+'x'*222+'\\settings.json'):
    key(ord('F'));key(13);paint('bad-path','short, local')
nrun=len(writer_runs)
pick=RA_SETTINGS;files[pick]=bytearray(b'{"theme":"System","language":"en-US"}')
key(13);paint('gui-preferences','No driver profiles')
assert len(writer_runs)==nrun
files[pick]=bytearray(restored);key(13);key(27)
packet=raw(1,1);msg(255);tick()
key(13);key(13);paint('enter-recording','Stop, then release')
msg(257,13);paint('enter-released','Too little data')
for i in range(24):sweep(i,.07)
key(13);settle();paint('fresh-plan','Apply')
files[RA_SETTINGS]+=b' '
key(13);paint('stale','Settings changed')
assert len(writer_runs)==nrun and bytes(files[RA_SETTINGS])==restored+b' '
key(27);key(27)
# One device can use a disabled default config with no per-device entry.
disabled=json.loads(restored);disabled['devices']=[];disabled['defaultDeviceConfig']['disable']=True
files[RA_SETTINGS]=bytearray(json.dumps(disabled).encode())
key(13)
for i in range(24):sweep(i,.07)
key(13);settle();paint('default-off','turned off for this mouse')
assert 'Apply' not in labels
key(27);key(27)
# Handle spaces and non-ASCII in paths, and respect Run's command length ceiling.
key(ord('A'))
RA_DIR='C:\\'+'É mouse '+('q'*110)+'\\'
RA_SETTINGS=RA_DIR+'settings.json';RA_WRITER=RA_DIR+'writer.exe'
files[RA_SETTINGS]=bytearray(restored);files[RA_WRITER]=bytearray(b'MZ')
pick=RA_SETTINGS;key(ord('F'));key(ord('S'));paint('long-command','shorter, writable')
assert not registry
key(ord('L'));assert len(writer_runs)==nrun+1
writer_wait=258
key(ord('L'));paint('writer-timeout','Writer status unknown');key(ord('L'))
assert len(writer_runs)==nrun+2 and not registry
print('PASS - unsafe paths, GUI preferences, Enter capture, stale preview, disabled default, Unicode path, long Run and writer timeout')

wr(0x140000,pack('4i',10,15,width+10,height+15));msg(0x2e0,0,0x140000)
animations_before=animations;animations=0;msg(0x1a);key(27);paint('changed-dpi','Find out if your sideways swipe drifts')
animations=animations_before
closing=True;msg(2)
print('PASS - %d paints at %d%%, animation %s, %d pens released, %s widths'%(paints,round(zoom*100),'on' if animations else 'off',destroyed,'Segoe UI' if fontdir else 'mock'))
