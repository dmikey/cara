from pathlib import Path
import configparser,subprocess,json,hashlib
p=Path(__file__).resolve().parent;adb='/Volumes/Fast/CaraBuild/cara-slide-main-profile-20261208/tools/platform-tools/adb';base=[adb,'-s','RGSLD005271591'];root='/sdcard/Android/data/org.cara.emu.debug/files/cara-emu'
def cmd(args):
 r=subprocess.run(base+args,capture_output=True,timeout=20);assert r.returncode==0,r.stderr.decode();return r.stdout.decode().strip()
assert cmd(['shell','pidof org.cara.emu.debug || true'])==''
c=configparser.ConfigParser();c.read(p/'R4/profile.ini')
for k in list(c['Debug']):
 if k.startswith('trace_'):c['Debug'][k]='False'
for k in ['gles_copy_image_census','gles_copy_image_rgb8','profile_frames_only','state_apply_cpu_profile','color_fill_framebuffer','depth_only_framebuffer','atlas_draw_framebuffer_cache','retain_readonly_color','noop_color_dce']:c['Debug'][k]='False'
for k in ['profile_replay_slot','profile_replay_stop']:c['Debug'][k]='0'
c['Debug']['diagnostic_lcd_frames']=''
# Keep earlier CPU-saving policies only in this owned private build for continuation.
c['Debug']['retain_color_no_images']='True';c['Debug']['idle_window_poll']='True'
with (p/'RGB8-PRIVATE-RESTORED.ini').open('w') as f:c.write(f)
cmd(['push',str(p/'RGB8-PRIVATE-RESTORED.ini'),root+'/config/config-mmj.ini'])
sha=hashlib.sha256((p/'RGB8-PRIVATE-RESTORED.ini').read_bytes()).hexdigest()
assert cmd(['shell','sha256sum '+root+'/config/config-mmj.ini']).split()[0]==sha
assert cmd(['shell','pidof org.cara.emu.debug || true'])==''
(p/'RGB8-PRIVATE-CLOSURE.json').write_text(json.dumps({'passed':True,'own_package':'org.cara.emu.debug','owned_pid_absent':True,'config_sha256':sha,'replay_and_observers_off':True,'rgb8_copy_default_off':True,'earlier_color_and_idle_private_cpu_paths_retained':True,'public_app_or_defaults_modified':False},indent=2)+'\n')
print('Private config restored and verified; owned process absent.')
