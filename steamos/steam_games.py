"""Install native Line Up shortcuts for the current Steam account, offline."""
import select, os, re, sys, struct, tempfile, zlib, subprocess, time, fcntl
from pathlib import Path

GAMES = ('Boostline','Driftline')
ART = {'portrait':'p','landscape':'','hero':'_hero','logo':'_logo','icon':'_icon'}
EMPTY = b'\0shortcuts\0\x08\x08'

def parse(raw):
    # Keep the original bytes (including unknown fields and nested tags) intact.
    def obj(i,depth):
        if depth > 16: raise ValueError('deep VDF')
        values = {}
        while raw[i] != 8:
            kind = raw[i]
            end = raw.index(0,i+1)
            key = raw[i+1:end].lower()
            i = end+1
            if key in values: raise ValueError('duplicate key')
            if kind == 0:
                value,i = obj(i,depth+1)
            elif kind == 1:
                end = raw.index(0,i)
                value,i = raw[i:end],end+1
            elif kind in (2,3,4,6,7,10):
                size = 8 if kind in (7,10) else 4
                value = int.from_bytes(raw[i:i+size],'little')
                i += size
            else: raise ValueError('unsupported VDF field')
            values[key] = value
        return values,i+1
    tree,end = obj(0,0)
    if end!=len(raw) or set(tree)!={b'shortcuts'} or not raw.endswith(b'\x08\x08'):
        raise ValueError('invalid shortcuts file')
    rows = tree[b'shortcuts']
    if not isinstance(rows,dict) or any(not k.isdigit() or not isinstance(v,dict) for k,v in rows.items()):
        raise ValueError('invalid entries')
    return rows

def entry(index,appid,name,exe,icon):
    def field(k,v):
        return (b'\x02'+k.encode()+b'\0'+struct.pack('<I',v) if isinstance(v,int)
                else b'\x01'+k.encode()+b'\0'+v.encode()+b'\0')
    fields = dict(appid=appid,AppName=name,Exe='"'+str(exe)+'"',StartDir='"'+str(exe.parent)+'"',
                  icon=str(icon),ShortcutPath='',LaunchOptions='',IsHidden=0,AllowDesktopConfig=1,
                  AllowOverlay=1,OpenVR=0,Devkit=0,DevkitGameID='',DevkitOverrideAppID=0,
                  LastPlayTime=0,FlatpakAppID='')
    return b'\0'+str(index).encode()+b'\0'+b''.join(field(k,v) for k,v in fields.items())+b'\0tags\0\x08\x08'

def account(home):
    for root in (home/'.local/share/Steam',home/'.steam/steam',home/'.steam/root',home/'.var/app/com.valvesoftware.Steam/.local/share/Steam'):
        users = root/'userdata'
        if not users.is_dir(): continue
        ids = {p.name:p for p in users.iterdir() if p.name.isdigit() and int(p.name)>0 and (p/'config').is_dir()}
        if not ids: continue
        if len(ids)==1: return next(iter(ids.values()))/'config'
        login = root/'config/loginusers.vdf'
        if login.is_file():
            for sid,block in re.findall(r'"(\d{17})"\s*\{([^{}]*)\}',login.read_text(errors='replace')):
                uid=str(int(sid)-76561197960265728)
                if uid in ids and re.search(r'"MostRecent"\s*"1"',block,re.I): return ids[uid]/'config'
        return None  # Never guess among multiple accounts.

def running():
    for proc in Path('/proc').iterdir():
        if proc.name.isdigit():
            try:
                if proc.stat().st_uid==os.getuid() and (proc/'comm').read_text().strip()=='steam': return int(proc.name)
            except OSError: pass
    return False

def atomic(path,data,replace=False):
    with tempfile.NamedTemporaryFile(dir=path.parent,delete=False) as f:
        tmp=Path(f.name)
        try:
            f.write(data)
            f.flush()
            os.fsync(f.fileno())
            if replace: os.replace(tmp,path)
            else: os.link(tmp,path)
        finally: tmp.unlink(missing_ok=True)

def register(config,games,art,active=running):
    target=config/'shortcuts.vdf'
    grid=config/'grid'
    if grid.is_symlink() or target.is_symlink(): raise ValueError('linked Steam file')
    grid.mkdir(exist_ok=True)
    with open(config/'.cove-games.lock','a') as lock:
        fcntl.flock(lock,fcntl.LOCK_EX)
        if target.exists() and target.stat().st_size>16777216: raise ValueError('oversize VDF')
        original=target.read_bytes() if target.exists() else None
        raw=original if original is not None else EMPTY
        rows=parse(raw)
        index=max(map(int,rows),default=-1)+1
        used={r.get(b'appid') for r in rows.values()}
        additions=[]
        plans=[]
        for name in GAMES:
            exe=games/name
            if not exe.is_file() or not os.access(exe,os.X_OK): continue
            existing=next((r for r in rows.values() if r.get(b'exe',b'').strip(b'"')==os.fsencode(exe)),None)
            if existing is not None:
                appid=existing.get(b'appid')
                if not isinstance(appid,int) or not appid: raise ValueError('invalid app ID')
            else:
                appid=zlib.crc32(('"'+str(exe)+'"'+name).encode())|0x80000000
                if appid in used: raise ValueError('shortcut ID in use')
                used.add(appid)
                additions.append(entry(index,appid,name,exe,grid/(str(appid)+'_icon.png')))
                index+=1
            for kind,suffix in ART.items():
                stem=str(appid)+suffix
                if not any(grid.glob(stem+'.*')):
                    plans.append((art/(name+'-'+kind+'.png'),grid/(stem+'.png')))
        if not additions and not plans: return 'ready'
        if active(): return 'pending'
        for source,dest in plans:
            atomic(dest,source.read_bytes())
        if additions:
            new=raw[:-2]+b''.join(additions)+raw[-2:]
            if len(parse(new))!=len(rows)+len(additions): raise ValueError('validation failed')
            if original is not None:
                backup=config/'shortcuts.vdf.cove-backup'
                if not backup.exists(): atomic(backup,original)
            if active(): return 'pending'
            if (target.read_bytes() if target.exists() else None)!=original: raise ValueError('Steam changed shortcuts')
            atomic(target,new,original is not None)
        return 'added'

def main():
    home=Path.home()
    games=home/'.local/opt/Cove-Games'
    if not any((games/name).is_file() for name in GAMES): return
    config=account(home)
    if not config: return print('no-account')
    if '--wait' in sys.argv:
        while (pid:=running()):
            try:
                fd=os.pidfd_open(pid)
                try: select.select([fd],[],[])
                finally: os.close(fd)
            except ProcessLookupError: continue
            except (AttributeError,OSError): time.sleep(3)
        if account(home)!=config: return
    result=register(config,games,Path(__file__).resolve().parent/'steam-art')
    if result=='pending' and '--wait' not in sys.argv:
        # A transient user job survives closing Cove. Never stop Steam or edit its live VDF.
        cmd=['systemd-run','--user','--quiet','--collect','--unit=cove-steam-games',
             sys.executable,str(Path(__file__).resolve()),'--wait']
        if subprocess.run(cmd,check=False).returncode and subprocess.run(
                ['systemctl','--user','is-active','--quiet','cove-steam-games.service']).returncode:
            result='retry'
    print(result)

if __name__=='__main__':
    try: main()
    except (OSError,ValueError,IndexError,AttributeError,TypeError): print('retry')
