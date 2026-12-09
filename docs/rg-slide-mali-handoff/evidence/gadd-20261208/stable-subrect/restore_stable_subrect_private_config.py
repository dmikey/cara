from pathlib import Path
import configparser,subprocess,json,hashlib
p=Path(__file__).resolve().parent
adb='/Volumes/Fast/CaraBuild/cara-slide-main-profile-20261208/tools/platform-tools/adb'
base=[adb,'-s','RGSLD005271591'];pkg='org.cara.emu.debug'
root='/sdcard/Android/data/'+pkg+'/files/cara-emu'
def cmd(args):
 r=subprocess.run(base+args,capture_output=True,timeout=20)
 assert r.returncode==0,r.stderr.decode(errors='replace')
 return r.stdout.decode().strip()
assert cmd(['shell','getprop ro.product.model'])=='RG Slide'
assert cmd(['shell','pidof '+pkg+' || true'])==''
c=configparser.ConfigParser();assert c.read(p/'CSO2/profile.ini')
for k in list(c['Debug']):
 if k.startswith('trace_'):c['Debug'][k]='False'
for k in ['surface_stable_subrect_ties','remap_layout_trace','remap_origin_profile','pica_completion_policy_reference','gles_copy_image_census','gles_copy_image_rgb8','profile_frames_only','state_apply_cpu_profile','color_fill_framebuffer','depth_only_framebuffer','atlas_draw_framebuffer_cache','retain_readonly_color','noop_color_dce']:
 c['Debug'][k]='False'
for k in ['profile_replay_slot','profile_replay_stop']:c['Debug'][k]='0'
c['Debug']['diagnostic_lcd_frames']=''
c['Debug']['retain_color_no_images']='True';c['Debug']['idle_window_poll']='True'
assert c['Play'].getboolean('fixed_guest_clock') and c['Play'].getint('guest_clock_percent')==100
assert not c['Play'].getboolean('adaptive_frame_skip') and c['Core'].getboolean('use_cpu_jit')
target=p/'STABLE-SUBRECT-PRIVATE-RESTORED.ini'
with target.open('w') as f:c.write(f)
cmd(['push',str(target),root+'/config/config-mmj.ini'])
sha=hashlib.sha256(target.read_bytes()).hexdigest()
assert cmd(['shell','sha256sum '+root+'/config/config-mmj.ini']).split()[0]==sha
assert cmd(['shell','pidof '+pkg+' || true'])==''
(p/'STABLE-SUBRECT-PRIVATE-CLOSURE.json').write_text(json.dumps({'passed':True,'owner_package':pkg,'pid_absent':True,'config_sha256':sha,'replay_and_all_diagnostic_observers_OFF':True,'failed_adoption_stable_ties_completion_reference_and_RGB8_OFF':True,'prior_color_idle_private_paths_ON':True,'JIT_fixed_guest_CPU100_AFS_OFF':True,'public_apps_changed':False},indent=2)+'\n')
print('Owned private configuration restored; JIT100, frame skip OFF; process absent.')
