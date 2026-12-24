"""Build a private, offline copy of a single-system OpenCore folder. No EFI writes."""
import hashlib
import os
from pathlib import Path
import plistlib
import re
import shutil
import subprocess
import sys
import tempfile

GUID = '7C436110-AB2A-4BBB-A880-FE41995C9F82'
ARGS = ('-itlwm_awdl_probe -itlwm_awdl_nobootcreate -itlwm_awdl_engine '
        'itlwm_awdl_engine_channel=6 -itlwm_awdl_template_tx -itlwm_awdl_mgmt '
        '-itlwm_awdl_rxtrace -btlfxa2dpcheck -btlfxadv24h32 -btleadv '
        '-btleadvlocalkeys -btleadvirklist -btleadvswirk -btleadvnodupfilter').split()
NEW = {'BlueToolB01':'BlueToolFixup', 'BTLEAdvFixup':'BTLEAdvFixup', 'AirportItlwm':'AirportItlwm'}
OLD = {'IntelBTPatcher','BlueToolFixup','ForbiddenItlwm','itlwm',*NEW}
BASE = ['Lilu','IntelBluetoothFirmware']

def require(ok, msg):
    if not ok:
        raise ValueError(msg)

def active(row):
    def ver(key, default):
        return tuple(map(int, row[key].split('.'))) if row[key] else default
    return (row['Enabled'] and row['Arch'] in ('Any','x86_64') and
            ver('MinKernel',(0,0,0)) <= (24,6,0) <= ver('MaxKernel',(999,0,0)))

def configure(cfg):
    require(cfg['Misc']['Security']['Vault']=='Optional','不支持受保护的 Vault 配置，请手动配置')
    rows = cfg['Kernel']['Add']
    names = [x['BundlePath'] for x in rows if active(x)]
    for name in BASE:
        require(names.count(name+'.kext')==1, '需要已启用的 '+name+'.kext')
    require(names.index('Lilu.kext') < names.index('IntelBluetoothFirmware.kext'),'请先调整 Lilu 顺序')
    keep = []
    for row in rows:
        path = row['BundlePath']
        if path in [k+'.kext' for k in NEW]:
            continue
        if active(row):
            if path in [k+'.kext' for k in OLD]:
                row['Enabled'] = False
            elif re.search('itlwm|intelbtpatcher|bluetool|btleadv',path,re.I):
                raise ValueError('未识别的驱动条目，请手动配置 '+path)
        keep.append(row)
    idx = next(i for i,r in enumerate(keep) if r['BundlePath']=='IntelBluetoothFirmware.kext' and active(r))+1
    keep[idx:idx] = [dict(Arch='x86_64',BundlePath=k+'.kext',Comment='Yammy C286 '+k,
        Enabled=True,ExecutablePath='Contents/MacOS/'+v,MinKernel='24.6.0',
        MaxKernel='24.6.0',PlistPath='Contents/Info.plist') for k,v in NEW.items()]
    cfg['Kernel']['Add'] = keep
    nv = cfg['NVRAM']['Add'][GUID]
    args = nv.get('boot-args','')
    require(isinstance(args,str) and not any(c in args for c in ('"',chr(39),chr(92))), '带引号的启动参数请手动合并')
    args = [a for a in args.split() if a not in ARGS and not a.startswith(
        ('-itlawdl','-itlwmlidwake','-itlwm_awdl_','itlwm_awdl_','-btleadv'))]
    nv['boot-args'] = ' '.join(args+ARGS)
    require(len(nv['boot-args'].encode())<1024,'启动参数过长')
    return cfg

def prepare(src, package, parent):
    src = src.resolve(strict=True)
    require(src.name=='OC' and (src/'OpenCore.efi').is_file() and (src/'Kexts').is_dir(),'请选择包含 OpenCore.efi 的 OC 文件夹')
    require(src not in parent.resolve().parents and src != parent.resolve(),'输出位置不能在输入目录中')
    require(not any(p.is_symlink() or not (p.is_dir() or p.is_file()) for p in src.rglob('*')), 'OC 含特殊文件，请手动处理')
    for k in BASE:
        require((src/'Kexts'/(k+'.kext')/'Contents/MacOS'/k).is_file(),'缺少 '+k)
    cfg = configure(plistlib.loads((src/'config.plist').read_bytes()))
    bundles = package/'Kexts'
    hashes = plistlib.loads((package/'kexts.plist').read_bytes())
    expected = {k+'.kext/Contents/'+p for k,v in NEW.items() for p in ('Info.plist','MacOS/'+v)}
    require(set(hashes)==expected,'文件清单不匹配')
    data = {p:(bundles/p).read_bytes() for p in expected}
    require(all(hashlib.sha256(b).hexdigest()==hashes[p] for p,b in data.items()),'驱动校验失败')
    tmp = Path(tempfile.mkdtemp(prefix='Yammy-C286-',dir=str(parent)))
    out = tmp/'OC'
    try:
        shutil.copytree(src,out,copy_function=shutil.copyfile)
        for k in NEW:
            dst = out/'Kexts'/(k+'.kext')
            if dst.exists():
                shutil.rmtree(dst)
        for name,b in data.items():
            f=out/'Kexts'/name
            f.parent.mkdir(parents=True,exist_ok=True)
            f.write_bytes(b)
            f.chmod(0o644 if name.endswith('.plist') else 0o755)
        (out/'config.plist').write_bytes(plistlib.dumps(cfg,sort_keys=False))
        require(plistlib.loads((out/'config.plist').read_bytes())==cfg,'配置写入校验失败')
        return out
    except BaseException:
        shutil.rmtree(tmp)
        raise

if __name__ == '__main__':
    try:
        require(os.geteuid()!=0,'请使用普通用户运行')
        require(subprocess.check_output(['/usr/bin/sw_vers','-buildVersion'],text=True).strip()=='24H32'
                and os.uname().machine=='x86_64','仅限 Intel macOS 24H32')
        choice = subprocess.check_output(['/usr/bin/osascript','-e',
            'POSIX path of (choose folder with prompt "选择单系统备用 EFI 中的 OC 文件夹。原目录保持不变。")'],text=True).rstrip('\n')
        out=prepare(Path(choice),Path(__file__).resolve().parent,Path.home())
        print('已生成副本',out,'\n请检查配置并运行匹配版本的 ocvalidate。副本内含本机信息，请勿分享。')
        subprocess.run(['/usr/bin/open','-R',str(out)])
    except Exception as exc:
        sys.exit('未完成，请参阅安装说明。'+str(exc))
