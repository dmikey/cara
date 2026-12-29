// Copyright 2026 Cara contributors. GPLv2 or later; see license.txt.
#import <Cocoa/Cocoa.h>
#include <SDL.h>
#include <cmath>
#include <fstream>
#include <filesystem>
#include <memory>
#include <utility>
#include "cara/native_mac/game_preferences.h"
#include "cara/native_mac/mac_library.h"
#include "cara/native_mac/mac_save_sync.h"
#include "cara/native_mac/mac_preferences_ui.h"
#include "cara/native_mac/game_menu.h"
#include "cara/apple_shader_storage.h"
#include "input_common/main.h"
#include "input_common/keyboard.h"
namespace {
using Cara::MacPreferences::DisplayScale;
using Cara::MacPreferences::Model;
using Cara::MacPreferences::PlaySettings;
using Cara::MacPreferences::ShaderPrediction;
using Cara::PlayMode;
std::optional<PlaySettings> saved_play_settings;
bool preferences_closed = false;
unsigned binding_revision = 0;
NSWindow* welcome_window=nil;
// The library is a normal top-level window. A modal session here blocks
// AppKit's About panel and keeps it below the library.
void FinishLibrary() {
    [NSApp stop:nil];
    [NSApp postEvent:[NSEvent otherEventWithType:NSEventTypeApplicationDefined
        location:NSZeroPoint modifierFlags:0 timestamp:0 windowNumber:0 context:nil
        subtype:0 data1:0 data2:0] atStart:NO];
}
NSWindow* settings_window=nil;
std::string startup_rom;
u64 active_title = 0;
bool has_profile = false;
std::string Read(const std::filesystem::path& p){std::ifstream f(p,std::ios::binary);return {std::istreambuf_iterator<char>(f),{}};}
std::filesystem::path ConfigPath(){const char* p=std::getenv("CARA_USER_DIR");if(!p||p[0]!='/')throw std::runtime_error("Choose a valid Cara data directory");return std::filesystem::path(p)/"config/sdl2-config.ini";}
std::filesystem::path GamePath() {
    return Cara::MacPreferences::ProfilePath(ConfigPath(), active_title);
}
std::string ReadGame() {
    if (!active_title) return {};
    const auto path = GamePath();
    if (std::filesystem::is_symlink(path) || std::filesystem::is_symlink(path.parent_path()) ||
        std::filesystem::is_symlink(ConfigPath().parent_path()))
        throw std::runtime_error("Game settings must stay inside the Cara config folder.");
    if (!std::filesystem::exists(path)) return {};
    if (!std::filesystem::is_regular_file(path) || std::filesystem::file_size(path) > 256 * 1024)
        throw std::runtime_error("Cannot read game settings.");
    std::ifstream f(path, std::ios::binary);
    if (!f) throw std::runtime_error("Cannot read game settings.");
    return {std::istreambuf_iterator<char>(f), {}};
}
void ApplyLayout(Cara::Desktop::Arrangement layout) {
    layout.revision = Cara::Desktop::screens.revision + 1;
    Cara::Desktop::screens = layout;
}
void InheritGlobal(const std::string& expected) {
    if (!active_title || ReadGame() != expected)
        throw std::runtime_error("Game settings changed. Reopen Settings.");
    const Model globals(Read(ConfigPath()));
    const auto controls = globals.Controls(Settings::values.current_input_profile);
    std::filesystem::remove(GamePath());
    has_profile = false;
    ApplyLayout({});
    ++binding_revision;
    Settings::ApplyInputProfile(controls);
    saved_play_settings = globals.play;
}
NSString* Text(const std::string& s){return [NSString stringWithUTF8String:s.c_str()]?:@"";}
std::string String(NSString* s){return s.UTF8String?:"";}
void Alert(NSString* title,NSString* detail){NSAlert* a=[[[NSAlert alloc]init]autorelease];a.messageText=title;a.informativeText=detail;[a runModal];}
NSTextField* Label(NSString* text,NSRect frame,CGFloat size=13){auto* f=[NSTextField labelWithString:text];f.frame=frame;f.font=[NSFont systemFontOfSize:size];f.lineBreakMode=NSLineBreakByWordWrapping;return f;}
NSButton* Button(NSString* text,NSRect frame,id target,SEL action){auto* b=[NSButton buttonWithTitle:text target:target action:action];b.frame=frame;b.bezelStyle=NSBezelStyleRounded;return b;}
std::string Description(const std::string& value){Common::ParamPackage p(value);const auto engine=p.Get("engine","");
 if(engine=="keyboard"){const int code=p.Get("code",0);const char* name=SDL_GetScancodeName(SDL_Scancode(code));return name&&*name?name:"Unbound";}
 if(engine=="sdl"){if(p.Has("axis_x"))return "Controller stick · axes "+p.Get("axis_x","")+" / "+p.Get("axis_y","");if(p.Has("button"))return "Controller button "+p.Get("button","");if(p.Has("hat"))return "Controller D-pad "+p.Get("direction","");return "Controller axis "+p.Get("axis","")+" "+p.Get("direction","");}
 return "Unbound";
}
SDL_Scancode Key(NSEvent* e){
 // Physical macOS virtual key positions, independent of typed text/Shift.
 static const std::map<unsigned,SDL_Scancode> keys={{0,SDL_SCANCODE_A},{1,SDL_SCANCODE_S},{2,SDL_SCANCODE_D},{3,SDL_SCANCODE_F},{4,SDL_SCANCODE_H},{5,SDL_SCANCODE_G},{6,SDL_SCANCODE_Z},{7,SDL_SCANCODE_X},{8,SDL_SCANCODE_C},{9,SDL_SCANCODE_V},{11,SDL_SCANCODE_B},{12,SDL_SCANCODE_Q},{13,SDL_SCANCODE_W},{14,SDL_SCANCODE_E},{15,SDL_SCANCODE_R},{16,SDL_SCANCODE_Y},{17,SDL_SCANCODE_T},{18,SDL_SCANCODE_1},{19,SDL_SCANCODE_2},{20,SDL_SCANCODE_3},{21,SDL_SCANCODE_4},{22,SDL_SCANCODE_6},{23,SDL_SCANCODE_5},{24,SDL_SCANCODE_EQUALS},{25,SDL_SCANCODE_9},{26,SDL_SCANCODE_7},{27,SDL_SCANCODE_MINUS},{28,SDL_SCANCODE_8},{29,SDL_SCANCODE_0},{30,SDL_SCANCODE_RIGHTBRACKET},{31,SDL_SCANCODE_O},{32,SDL_SCANCODE_U},{33,SDL_SCANCODE_LEFTBRACKET},{34,SDL_SCANCODE_I},{35,SDL_SCANCODE_P},{36,SDL_SCANCODE_RETURN},{37,SDL_SCANCODE_L},{38,SDL_SCANCODE_J},{39,SDL_SCANCODE_APOSTROPHE},{40,SDL_SCANCODE_K},{41,SDL_SCANCODE_SEMICOLON},{42,SDL_SCANCODE_BACKSLASH},{43,SDL_SCANCODE_COMMA},{44,SDL_SCANCODE_SLASH},{45,SDL_SCANCODE_N},{46,SDL_SCANCODE_M},{47,SDL_SCANCODE_PERIOD},{48,SDL_SCANCODE_TAB},{49,SDL_SCANCODE_SPACE},{50,SDL_SCANCODE_GRAVE},{51,SDL_SCANCODE_BACKSPACE},{53,SDL_SCANCODE_ESCAPE},{56,SDL_SCANCODE_LSHIFT},{58,SDL_SCANCODE_LALT},{59,SDL_SCANCODE_LCTRL},{60,SDL_SCANCODE_RSHIFT},{61,SDL_SCANCODE_RALT},{62,SDL_SCANCODE_RCTRL},{123,SDL_SCANCODE_LEFT},{124,SDL_SCANCODE_RIGHT},{125,SDL_SCANCODE_DOWN},{126,SDL_SCANCODE_UP}};
 const auto i=keys.find(e.keyCode);return i==keys.end()?SDL_SCANCODE_UNKNOWN:i->second;
}
}
// Paint the window background as part of the content view as well, so native
// view snapshots contain the same background as the displayed window.
@interface CaraPreferencesRoot:NSView
@end
@implementation CaraPreferencesRoot
-(void)drawRect:(NSRect)rect{[[NSColor windowBackgroundColor]setFill];NSRectFill(rect);[super drawRect:rect];}
@end
@interface CaraPreferencesActions:NSObject<NSTableViewDataSource,NSTableViewDelegate,NSWindowDelegate,NSTabViewDelegate>{
@public std::unique_ptr<Model> model;NSTableView* table;NSPopUpButton* engine;NSTextField* status;NSButton* bind;
NSTabView* tabs;
NSButton* tab_buttons[4];
NSTextField* shaderSummary;
NSButton* clearShaders;
NSPopUpButton *mode, *scale, *arrangement, *renderScale, *predictiveShaders;
NSButton* instantResume;
NSButton* stylus;
std::string previousGameSettings;
NSButton *lcd_color;
NSButton *smooth_edges;
NSButton *stereo_sbs;
NSButton *customTextures, *fixedClock, *limitSpeed, *frameSkip, *resetTuning;
NSSlider *guestClock, *maximumSpeed;
NSTextField *guestClockValue, *maximumSpeedValue, *modeDescription;
NSInteger waiting;id key_monitor;NSTimer* timer;std::vector<std::unique_ptr<InputCommon::Polling::DevicePoller>> pollers;
}
-(void)change:(id)sender;-(void)save:(id)sender;-(void)cancel:(id)sender;-(void)reset:(id)sender;-(void)tick:(id)sender;
-(void)updatePlayControls;
-(void)useGlobal:(id)sender;
-(void)selectSettingsTab:(NSButton*)sender;
-(void)changePlayOption:(id)sender;
-(void)restorePlayTuning:(id)sender;
-(void)accept:(const std::string&)value;-(void)stopBinding;-(NSEvent*)handleKey:(NSEvent*)event;
@end
@implementation CaraPreferencesActions
-(id)init {if((self=[super init]))waiting=-1;return self;}
-(NSInteger)numberOfRowsInTableView:(NSTableView*)view{(void)view;return model->buttons.size()+10;}
-(id)tableView:(NSTableView*)view objectValueForTableColumn:(NSTableColumn*)column row:(NSInteger)row{
 (void)view;const bool name=[column.identifier isEqualToString:@"action"];
 if(row<(NSInteger)model->buttons.size()){const auto& b=model->buttons[row];return Text(name?b.label:Description(b.value));}
 const auto n=row-model->buttons.size();const auto& a=model->analogs[n/5];const unsigned d=n%5;
 const char* dirs[]={"Up","Down","Left","Right"};if(d==4)return Text(name?a.label+" · controller stick":a.use_controller?Description(a.controller):"Keyboard / button directions");
 return Text(name?a.label+" "+dirs[d]:a.use_controller?"Using controller stick":Description(a.directions[d]));
}
-(void)tableViewSelectionDidChange:(NSNotification*)note{(void)note;bind.enabled=table.selectedRow>=0;}
-(NSEvent*)handleKey:(NSEvent*)e{
   if(self->waiting<0||e.modifierFlags&NSEventModifierFlagCommand)return e;
   if(e.keyCode==53){[self stopBinding];self->status.stringValue=@"Binding cancelled.";return nil;}
   const auto n=self->waiting-(NSInteger)self->model->buttons.size();if(n>=0&&n%5==4)return e;
   const auto code=Key(e);if(code!=SDL_SCANCODE_UNKNOWN){[self accept:Cara::MacPreferences::Keyboard(code)];return nil;}return e;
}
-(void)stopBinding{for(auto& p:pollers)p->Stop();pollers.clear();waiting=-1;}
-(void)change:(id)sender{
 (void)sender;[self stopBinding];waiting=table.selectedRow;if(waiting<0)return;
 const bool analog=waiting>=(NSInteger)model->buttons.size()&&(waiting-model->buttons.size())%5==4;
 pollers=InputCommon::Polling::GetPollers(analog?InputCommon::Polling::DeviceType::Analog:InputCommon::Polling::DeviceType::Button);
 for(auto& p:pollers)p->Start();
 status.stringValue=analog?@"Move the stick right, then down. Escape cancels.":@"Press a key or press and release a controller button. Escape cancels.";
}
-(void)accept:(const std::string&)value{
 if(waiting<0)return;const auto row=waiting;
 if(row<(NSInteger)model->buttons.size())model->buttons[row].value=value;
 else{const auto n=row-model->buttons.size();auto& a=model->analogs[n/5];if(n%5==4){a.controller=value;a.use_controller=true;}else{a.directions[n%5]=value;a.use_controller=false;}}
 [self stopBinding];[table reloadData];status.stringValue=@"Binding updated. Save applies controls to your current game.";
}
-(void)tick:(id)sender{
 (void)sender;SDL_PumpEvents();if(waiting<0)return;
 for(auto& p:pollers){auto value=p->GetNextInput();if(value.Has("engine")){[self accept:value.Serialize()];break;}}
}
-(void)refreshShaderStorage {
    const auto cache = Cara::AppleShaderStorage::Inspect(ConfigPath().parent_path().parent_path().string());
    clearShaders.enabled = !active_title && cache.files && !cache.failed;
    shaderSummary.stringValue = cache.failed ? @"Shader cache unavailable" :
        [NSString stringWithFormat:@"Shader cache for all games · %@",
         [NSByteCountFormatter stringFromByteCount:cache.bytes countStyle:NSByteCountFormatterCountStyleFile]];
}
-(void)clearShaderCache:(id)sender {
    (void)sender;
    if (active_title) return;
    NSAlert* alert = [[[NSAlert alloc] init] autorelease];
    alert.messageText = @"Clear the shader cache for all games?";
    alert.informativeText = @"Games may pause while shaders rebuild. This won’t affect your games or saves.";
    [alert addButtonWithTitle:@"Cancel"];
    [alert addButtonWithTitle:@"Clear Cache"];
    if ([alert runModal] != NSAlertSecondButtonReturn || active_title) return;
    const auto result = Cara::AppleShaderStorage::Inspect(ConfigPath().parent_path().parent_path().string(), true);
    [self refreshShaderStorage];
    if (result.failed) shaderSummary.stringValue = @"Couldn’t clear all shader files.";
}
-(void)updatePlayControls {
    const auto& play = model->play;
    const bool performance = play.mode == PlayMode::Performance;
    [mode selectItemAtIndex:performance ? 1 : 0];
    fixedClock.state = !performance || play.fixed_guest_clock ? NSControlStateValueOn : NSControlStateValueOff;
    limitSpeed.state = !performance || play.limit_speed ? NSControlStateValueOn : NSControlStateValueOff;
    stylus.state = play.controller_stylus ? NSControlStateValueOn : NSControlStateValueOff;
    instantResume.state = play.instant_resume ? NSControlStateValueOn : NSControlStateValueOff;
    frameSkip.state = play.SkipHostFrames() ? NSControlStateValueOn : NSControlStateValueOff;
    fixedClock.enabled = limitSpeed.enabled = frameSkip.enabled = resetTuning.enabled = performance;
    guestClock.enabled = performance && play.fixed_guest_clock;
    maximumSpeed.enabled = performance && play.limit_speed;
    guestClock.integerValue = performance ? play.guest_clock_percent : 100;
    maximumSpeed.integerValue = performance ? play.maximum_speed_percent : 100;
    guestClock.hidden = !guestClock.enabled;
    maximumSpeed.hidden = !maximumSpeed.enabled;
    guestClockValue.stringValue = performance && !play.fixed_guest_clock
        ? @"Automatic" : [NSString stringWithFormat:@"%ld%%", long(guestClock.integerValue)];
    maximumSpeedValue.stringValue = performance && !play.limit_speed
        ? @"Unlimited" : [NSString stringWithFormat:@"%ld%%", long(maximumSpeed.integerValue)];
    modeDescription.stringValue = performance
        ? @"Cara adjusts the guest clock under load unless you set a fixed clock. Guest GPU timing applies when you open a game."
        : @"Locks guest clock and speed to 100%. Guest GPU timing applies when you open a game.";
    [predictiveShaders selectItemAtIndex:static_cast<NSInteger>(play.predictive_shaders)];
    [renderScale selectItemAtIndex:play.render_scale - 1];
    lcd_color.state = play.lcd_color ? NSControlStateValueOn : NSControlStateValueOff;
    smooth_edges.state = play.smooth_edges ? NSControlStateValueOn : NSControlStateValueOff;
    stereo_sbs.state = play.stereo_sbs ? NSControlStateValueOn : NSControlStateValueOff;
    customTextures.state = play.custom_textures ? NSControlStateValueOn : NSControlStateValueOff;
    [scale selectItemWithTag:static_cast<NSInteger>(play.display_scale)];
}
-(void)changePlayOption:(id)sender {
    auto& play = model->play;
    if (sender == mode)
        play.mode = mode.indexOfSelectedItem == 0 ? PlayMode::Accuracy : PlayMode::Performance;
    else if (sender == fixedClock)
        play.fixed_guest_clock = fixedClock.state == NSControlStateValueOn;
    else if (sender == limitSpeed)
        play.limit_speed = limitSpeed.state == NSControlStateValueOn;
    else if (sender == stylus) play.controller_stylus = stylus.state == NSControlStateValueOn;
    else if (sender == instantResume)
        play.instant_resume = instantResume.state == NSControlStateValueOn;
    else if (sender == frameSkip)
        play.adaptive_frame_skip = frameSkip.state == NSControlStateValueOn;
    else if (sender == guestClock)
        play.guest_clock_percent = 5 * std::lround(guestClock.doubleValue / 5);
    else if (sender == maximumSpeed)
        play.maximum_speed_percent = 5 * std::lround(maximumSpeed.doubleValue / 5);
    else if (sender == predictiveShaders)
        play.predictive_shaders = static_cast<ShaderPrediction>(predictiveShaders.indexOfSelectedItem);
    else if (sender == renderScale)
        play.render_scale = static_cast<unsigned>(renderScale.indexOfSelectedItem + 1);
    else if (sender == lcd_color) play.lcd_color = lcd_color.state == NSControlStateValueOn;
    else if (sender == smooth_edges) play.smooth_edges = smooth_edges.state == NSControlStateValueOn;
    else if (sender == stereo_sbs) play.stereo_sbs = stereo_sbs.state == NSControlStateValueOn;
    else if (sender == customTextures)
        play.custom_textures = customTextures.state == NSControlStateValueOn;
    else if (sender == scale)
        play.display_scale = static_cast<DisplayScale>(scale.selectedTag);
    [self updatePlayControls];
}
-(void)openTextures:(id)sender {
    (void)sender;
    try {
        auto root = ConfigPath().parent_path().parent_path() / "load" / "textures";
        if (active_title) root /= String([NSString stringWithFormat:@"%016llX",(unsigned long long)active_title]);
        std::filesystem::create_directories(root);
        [NSWorkspace.sharedWorkspace openURL:[NSURL fileURLWithPath:Text(root.string()) isDirectory:YES]];
    } catch (const std::exception& e) {
        Alert(@"Cannot open texture folder", Text(e.what()));
    }
}
-(void)restorePlayTuning:(id)sender {
    (void)sender;
    auto& play = model->play;
    const bool stylusBefore = play.controller_stylus;
    const bool resumeBefore = play.instant_resume;
    const auto modeBefore = play.mode;
    const auto filterBefore = play.texture_filter;
    const auto predictionBefore = play.predictive_shaders;
    const auto resolutionBefore = play.render_scale;
    const bool lcd_colorBefore = play.lcd_color;
    const bool smooth_edgesBefore = play.smooth_edges;
    const bool stereo_sbsBefore = play.stereo_sbs;
    const bool texturesBefore = play.custom_textures;
    const auto scaleBefore = play.display_scale;
    const auto supersamplingBefore = play.metal_supersampling;
    const auto asyncBefore = play.async_metal_shaders;
    play = PlaySettings{};
    play.mode = modeBefore;
    play.instant_resume = resumeBefore;
    play.controller_stylus = stylusBefore;
    play.texture_filter = filterBefore;
    play.predictive_shaders = predictionBefore;
    play.render_scale = resolutionBefore;
    play.lcd_color = lcd_colorBefore;
    play.smooth_edges = smooth_edgesBefore;
    play.stereo_sbs = stereo_sbsBefore;
    play.custom_textures = texturesBefore;
    play.display_scale = scaleBefore;
    play.async_metal_shaders = asyncBefore;
    play.metal_supersampling = supersamplingBefore;
    [self updatePlayControls];
}
-(void)selectSettingsTab:(NSButton*)sender {
    const auto index = sender.tag;
    [tabs selectTabViewItemAtIndex:index];
    // Clicking the active control should leave it selected.
    sender.state = NSControlStateValueOn;
}
-(void)tabView:(NSTabView*)tabView didSelectTabViewItem:(NSTabViewItem*)item {
    const auto selected = [tabView indexOfTabViewItem:item];
    for (NSInteger index = 0; index < tabView.numberOfTabViewItems; ++index) {
        auto* control = tab_buttons[index];
        const bool active = index == selected;
        control.state = active ? NSControlStateValueOn : NSControlStateValueOff;
        const auto size = [NSFont systemFontSize];
        control.font = active ? [NSFont boldSystemFontOfSize:size] : [NSFont systemFontOfSize:size];
    }
}
-(void)tabView:(NSTabView*)tabView willSelectTabViewItem:(NSTabViewItem*)item {
    (void)tabView;
    if (![item.label isEqualToString:@"Controls"] && waiting >= 0) {
        [self stopBinding];
        status.stringValue = @"Binding cancelled.";
    }
}
-(void)save:(id)sender{
 (void)sender;[self stopBinding];try{
  const auto path = GamePath();
  if (ReadGame() != previousGameSettings ||
      ((!active_title || previousGameSettings.empty()) && Read(ConfigPath()) != model->original))
      throw std::runtime_error("Settings changed elsewhere. Close and reopen Settings to reload them.");
  model->backend = String([engine.selectedItem representedObject]);
  auto layout = Cara::Desktop::screens;
  if (active_title) layout.mode = static_cast<Cara::Desktop::Mode>(arrangement.indexOfSelectedItem);
  const auto text = active_title ? Cara::MacPreferences::SaveProfile(*model, active_title, layout)
                                 : model->Serialize(Cara::MacPreferences::JitAvailable());
  if (active_title && !Cara::MacPreferences::ValidProfile(text, active_title))
      throw std::runtime_error("Could not validate game settings.");
  if(std::filesystem::is_symlink(path)||std::filesystem::is_symlink(path.parent_path()))throw std::runtime_error("Settings path must be inside the Cara data directory");
  std::filesystem::create_directories(path.parent_path());NSError* error=nil;
  NSData* data=[NSData dataWithBytes:text.data() length:text.size()];
  if(![data writeToFile:Text(path.string()) options:NSDataWritingAtomic error:&error])throw std::runtime_error(String(error.localizedDescription));
  if (active_title) {
      ApplyLayout(layout);
      has_profile = true;
  }
  ++binding_revision;
  model->original=text;Settings::ApplyInputProfile(model->Controls(Settings::values.current_input_profile));
  saved_play_settings=model->play;[NSApp stopModalWithCode:NSModalResponseOK];
 }catch(const std::exception& e){Alert(@"Could not save settings",Text(e.what()));}
}
-(void)useGlobal:(id)sender {
    (void)sender;
    [self stopBinding];
    NSAlert* alert = [[[NSAlert alloc] init] autorelease];
    alert.messageText = @"Use global settings for this game?";
    alert.informativeText = @"This removes its custom settings and layout. CPU engine and resolution changes apply next time you open the game.";
    [alert addButtonWithTitle:@"Cancel"];
    [alert addButtonWithTitle:@"Use Global Settings"];
    if ([alert runModal] != NSAlertSecondButtonReturn) return;
    try {
        InheritGlobal(previousGameSettings);
        [NSApp stopModalWithCode:NSModalResponseOK];
    } catch (const std::exception& e) { Alert(@"Could not reset settings", Text(e.what())); }
}
-(void)cancel:(id)sender{(void)sender;[self stopBinding];[NSApp abortModal];}
-(BOOL)windowShouldClose:(NSWindow*)window{(void)window;[self cancel:nil];return NO;}
-(void)reset:(id)sender{(void)sender;[self stopBinding];const auto original=model->original;const auto backend=model->backend;const auto play=model->play;model=std::make_unique<Model>();model->original=original;model->backend=backend;model->play=play;[table reloadData];status.stringValue=@"Default bindings restored. Save to keep them.";}
@end
namespace {
NSView* PreferencesTab(NSTabView* tabs, NSString* title) {
    auto* item = [[[NSTabViewItem alloc] initWithIdentifier:title] autorelease];
    item.label = title;
    item.view = [[[NSView alloc] initWithFrame:NSMakeRect(0, 0, 560, 321)] autorelease];
    [tabs addTabViewItem:item];
    return item.view;
}
NSButton* PlayCheckbox(NSString* title, NSRect frame, CaraPreferencesActions* actions) {
    auto* button = [NSButton checkboxWithTitle:title target:actions action:@selector(changePlayOption:)];
    button.frame = frame;
    return button;
}
NSSlider* PlaySlider(NSString* title, CGFloat y, double minimum, CaraPreferencesActions* actions) {
    auto* slider = [NSSlider sliderWithValue:100 minValue:minimum maxValue:200
                                      target:actions action:@selector(changePlayOption:)];
    slider.frame = NSMakeRect(235, y, 242, 22);
    slider.continuous = YES;
    slider.numberOfTickMarks = static_cast<NSInteger>((200 - minimum) / 5) + 1;
    slider.allowsTickMarkValuesOnly = YES;
    [slider setAccessibilityLabel:title];
    return slider;
}
CaraPreferencesActions* BuildPreferences(){
 const auto local = ReadGame();
 const auto valid = Cara::MacPreferences::ValidProfile(local, active_title);
 auto* a=[[CaraPreferencesActions alloc]init];
 a->previousGameSettings = local;
 a->model = std::make_unique<Model>(valid ? local : Read(ConfigPath()));
 auto* window=[[NSWindow alloc]initWithContentRect:NSMakeRect(0,0,620,439) styleMask:NSWindowStyleMaskTitled|NSWindowStyleMaskClosable backing:NSBackingStoreBuffered defer:NO];window.title=@"Cara Settings";window.releasedWhenClosed=NO;window.delegate=a;settings_window=window;
 window.contentView=[[[CaraPreferencesRoot alloc]initWithFrame:window.contentView.bounds]autorelease];auto* root=window.contentView;
 a->tabs=[[[NSTabView alloc]initWithFrame:NSMakeRect(18,63,584,326)]autorelease];
 a->tabs.tabViewType=NSNoTabsBezelBorder;
 if (active_title) {
     window.title = @"Cara Settings — This Game";
     [root addSubview:Label(@"Save applies only to this game.", NSMakeRect(414,398,195,22),12)];
     if (!local.empty())
         [root addSubview:Button(@"Use Global Settings…",NSMakeRect(18,18,181,32),a,@selector(useGlobal:))];
 }
 auto* emulation=PreferencesTab(a->tabs,@"Emulation");
 auto* display=PreferencesTab(a->tabs,@"Display");
 auto* controls=PreferencesTab(a->tabs,@"Controls");
 a->tabs.delegate=a;
 [root addSubview:a->tabs];
 NSMutableArray<NSString*>* tabTitles = [@[@"Emulation", @"Display", @"Controls"] mutableCopy];
 [tabTitles autorelease];
#ifdef CARA_MAC_ATLAS_PIPELINE
 auto* shaders = PreferencesTab(a->tabs, @"Shaders");
 [tabTitles addObject:@"Shaders"];
 [shaders addSubview:Label(@"Predictive Shader Compilation",NSMakeRect(15,266,294,26))];
 a->predictiveShaders = [[[NSPopUpButton alloc] initWithFrame:NSMakeRect(314,266,194,30) pullsDown:NO] autorelease];
 [a->predictiveShaders addItemsWithTitles:@[@"Automatic", @"On", @"Off"]];
 a->predictiveShaders.target = a;
 a->predictiveShaders.action = @selector(changePlayOption:);
 [shaders addSubview:a->predictiveShaders];
 [shaders addSubview:Label(@"Automatic uses tested game and Mac combinations only. On prepares saved shaders between frames when the speed limit is on. Reopen your game to apply.",NSMakeRect(15,201,528,58))];
 a->shaderSummary = Label(@"",NSMakeRect(15,148,528,28));
 [shaders addSubview:a->shaderSummary];
 a->clearShaders = Button(@"Clear Shader Cache…",NSMakeRect(15,104,210,32),a,@selector(clearShaderCache:));
 [shaders addSubview:a->clearShaders];
 [shaders addSubview:Label(active_title ? @"Close your game to clear the cache from the library." : @"Cara automatically rebuilds incompatible shaders. Clear the cache if you see persistent graphics glitches.",NSMakeRect(15,30,528,63))];
 [a refreshShaderStorage];
#endif
 for (NSInteger index = 0; index < tabTitles.count; ++index) {
     auto* button = Button(tabTitles[index], NSMakeRect(18 + 98 * index, 392, 96, 32),
                           a, @selector(selectSettingsTab:));
     [button setButtonType:NSButtonTypePushOnPushOff];
     button.tag=index;
     a->tab_buttons[index]=button;
     [root addSubview:button];
 }
 [a tabView:a->tabs didSelectTabViewItem:a->tabs.selectedTabViewItem];

 [emulation addSubview:Label(@"CPU engine",NSMakeRect(15,281,125,22))];
 a->engine=[[[NSPopUpButton alloc]initWithFrame:NSMakeRect(141,277,340,30) pullsDown:NO]autorelease];
 [a->engine setAccessibilityLabel:@"CPU engine"];
 for(auto entry:{std::pair{"FastInterp","fastinterp"},std::pair{"JIT (Dynarmic, experimental)","jit"},std::pair{"Interpreter (compatibility)","dyncom"}}){[a->engine addItemWithTitle:Text(entry.first)];a->engine.lastItem.representedObject=Text(entry.second);if(entry.second==std::string("jit"))a->engine.lastItem.enabled=Cara::MacPreferences::JitAvailable();}
 a->engine.menu.autoenablesItems=NO;NSInteger selected=0;for(NSInteger i=0;i<a->engine.numberOfItems;++i)if(String([a->engine itemAtIndex:i].representedObject)==a->model->backend)selected=i;
 [a->engine selectItemAtIndex:selected];[emulation addSubview:a->engine];
 [emulation addSubview:Label(@"CPU engine changes apply to the next game.",NSMakeRect(15,253,522,20))];
 [emulation addSubview:Label(@"Play mode",NSMakeRect(15,209,125,22))];
 a->mode=[[[NSPopUpButton alloc]initWithFrame:NSMakeRect(141,205,194,30) pullsDown:NO]autorelease];
 [a->mode setAccessibilityLabel:@"Play mode"];
 [a->mode addItemsWithTitles:@[@"Accuracy",@"Performance"]];
 a->mode.target=a;a->mode.action=@selector(changePlayOption:);[emulation addSubview:a->mode];
 a->modeDescription=Label(@"",NSMakeRect(15,172,528,28));
 [emulation addSubview:a->modeDescription];

 a->fixedClock=PlayCheckbox(@"Use fixed guest clock",NSMakeRect(15,134,213,22),a);
 a->guestClock=PlaySlider(@"Guest Clock percentage",134,25,a);
 a->guestClockValue=Label(@"",NSMakeRect(486,134,78,22));
 a->limitSpeed=PlayCheckbox(@"Limit game speed",NSMakeRect(15,101,213,22),a);
 a->maximumSpeed=PlaySlider(@"Game speed limit percentage",101,50,a);
 a->maximumSpeedValue=Label(@"",NSMakeRect(486,101,78,22));
 a->frameSkip=PlayCheckbox(@"Adaptive frame skip",NSMakeRect(15,67,220,22),a);
 [emulation addSubview:a->fixedClock];[emulation addSubview:a->guestClock];[emulation addSubview:a->guestClockValue];
 [emulation addSubview:a->limitSpeed];[emulation addSubview:a->maximumSpeed];[emulation addSubview:a->maximumSpeedValue];
 [emulation addSubview:a->frameSkip];
 [emulation addSubview:Label(@"Limits screen updates without skipping guest GPU work.",NSMakeRect(239,64,301,22))];
 a->resetTuning=Button(@"Reset performance settings",NSMakeRect(15,16,213,32),a,@selector(restorePlayTuning:));
 [emulation addSubview:a->resetTuning];
 a->instantResume=PlayCheckbox(@"Instant resume",NSMakeRect(239,32,298,24),a);
 a->instantResume.toolTip=@"Turning this off also stops automatic recovery saves.";
 [emulation addSubview:a->instantResume];
 [emulation addSubview:Label(@"Hold Shift when opening a game to start fresh.",NSMakeRect(239,10,310,22),12)];
 if (active_title) {
     [display addSubview:Label(@"Layout",NSMakeRect(15,58,125,22))];
     a->arrangement=[[[NSPopUpButton alloc]initWithFrame:NSMakeRect(141,54,220,30) pullsDown:NO]autorelease];
     [a->arrangement setAccessibilityLabel:@"Game layout"];
     [a->arrangement addItemsWithTitles:@[@"Stacked",@"Side by Side",@"Picture in Picture"]];
     [a->arrangement selectItemAtIndex:static_cast<NSInteger>(Cara::Desktop::screens.mode)];
     [display addSubview:a->arrangement];
     [display addSubview:Label(@"Save also remembers screen order, FPS visibility and inset size and position.",NSMakeRect(15,12,535,36),12)];
 }

 [display addSubview:Label(@"Scaling",NSMakeRect(15,281,125,22))];
 a->scale=[[[NSPopUpButton alloc]initWithFrame:NSMakeRect(141,277,194,30) pullsDown:NO]autorelease];
 [a->scale setAccessibilityLabel:@"Display scaling"];
 [a->scale addItemsWithTitles:@[@"Native (Fit)",@"Lossless 2×",@"Lossless 4×"]];
 [a->scale itemAtIndex:0].tag=static_cast<NSInteger>(DisplayScale::Fit);
 [a->scale itemAtIndex:1].tag=static_cast<NSInteger>(DisplayScale::Lossless2x);
 [a->scale itemAtIndex:2].tag=static_cast<NSInteger>(DisplayScale::Lossless4x);
 a->scale.target=a;a->scale.action=@selector(changePlayOption:);[display addSubview:a->scale];
 [display addSubview:Label(@"Lossless scaling uses whole pixels when the window is large enough.",NSMakeRect(15,245,528,24),12)];
 [display addSubview:Label(@"3D resolution",NSMakeRect(15,210,125,22))];
 a->renderScale=[[[NSPopUpButton alloc]initWithFrame:NSMakeRect(141,205,194,30) pullsDown:NO]autorelease];
 [a->renderScale setAccessibilityLabel:@"3D resolution"];
 [a->renderScale addItemsWithTitles:@[@"1× Native",@"2× Native",@"3× Native",@"4× Native"]];
 a->renderScale.target=a;a->renderScale.action=@selector(changePlayOption:);
 [display addSubview:a->renderScale];
 a->customTextures=PlayCheckbox(@"Use custom textures",NSMakeRect(15,163,230,26),a);
 a->lcd_color=PlayCheckbox(@"LCD colors",NSMakeRect(15,106,176,26),a);
 [display addSubview:a->lcd_color];
 a->smooth_edges=PlayCheckbox(@"Smooth edges",NSMakeRect(191,106,176,26),a);
 [display addSubview:a->smooth_edges];
 a->stereo_sbs=PlayCheckbox(@"Side-by-side 3D",NSMakeRect(367,106,176,26),a);
 [display addSubview:a->stereo_sbs];
 [display addSubview:a->customTextures];
 [display addSubview:Button(@"Open Texture Folder…",NSMakeRect(268,159,210,32),a,@selector(openTextures:))];
 [display addSubview:Label(@"Reopen to apply. LCD colors approximate the original display.",NSMakeRect(15,134,528,22),12)];
 a->stereo_sbs.toolTip=@"For 3D games on displays that combine left and right views.";
 [a updatePlayControls];

 [controls addSubview:Label(@"Select an action to change its keyboard key, controller button or stick.",NSMakeRect(15,283,528,25))];
 auto* scroll=[[[NSScrollView alloc]initWithFrame:NSMakeRect(15,112,528,167)]autorelease];scroll.hasVerticalScroller=YES;scroll.borderType=NSBezelBorder;
 a->table=[[[NSTableView alloc]initWithFrame:scroll.bounds]autorelease];a->table.rowHeight=28;a->table.allowsMultipleSelection=NO;a->table.dataSource=a;a->table.delegate=a;
 for(auto col:{std::pair{@"action",@"Action"},std::pair{@"binding",@"Binding"}}){auto* c=[[[NSTableColumn alloc]initWithIdentifier:col.first]autorelease];c.title=col.second;c.width=[col.first isEqualToString:@"action"]?214:292;[a->table addTableColumn:c];}
 scroll.documentView=a->table;[controls addSubview:scroll];
 a->stylus=PlayCheckbox(@"Use right stick as stylus · Press R3 to touch the lower screen",NSMakeRect(15,80,528,26),a);
 a->stylus.state=a->model->play.controller_stylus ? NSControlStateValueOn : NSControlStateValueOff;
 [controls addSubview:a->stylus];
 a->bind=Button(@"Change binding…",NSMakeRect(15,44,164,32),a,@selector(change:));a->bind.enabled=NO;[controls addSubview:a->bind];[controls addSubview:Button(@"Restore default controls",NSMakeRect(189,44,190,32),a,@selector(reset:))];
 a->status=Label(@"Controls apply on Save.",NSMakeRect(15,8,528,30));[controls addSubview:a->status];
 [root addSubview:Button(@"Cancel",NSMakeRect(402,18,90,32),a,@selector(cancel:))];auto* save=Button(@"Save",NSMakeRect(502,18,100,32),a,@selector(save:));save.keyEquivalent=@"\r";[root addSubview:save];
 window.initialFirstResponder=a->tab_buttons[0];
 [window center];return a;
}
void CleanupPreferences(CaraPreferencesActions* a){[a stopBinding];if(a->key_monitor)[NSEvent removeMonitor:a->key_monitor];[a->timer invalidate];if(auto* k=InputCommon::GetKeyboard())k->ReleaseAllKeys();SDL_FlushEvents(SDL_KEYDOWN,SDL_KEYUP);[settings_window close];[settings_window release];settings_window=nil;[a release];}
}
@interface CaraWelcomeActions:NSObject<NSWindowDelegate>
-(void)open:(id)sender;-(void)settings:(id)sender;-(void)quit:(id)sender;
@end
@implementation CaraWelcomeActions
-(void)open:(id)sender{(void)sender;Cara::MacUI::HandleStartupOpen();}
-(void)settings:(id)sender{(void)sender;Cara::MacUI::ShowPreferences();}
-(void)quit:(id)sender{(void)sender;FinishLibrary();}
-(BOOL)windowShouldClose:(NSWindow*)window{(void)window;FinishLibrary();return NO;}
@end
namespace Cara::MacUI {
std::optional<PlaySettings> ActivateGameSettings(std::uint64_t title) {
    active_title = title;
    has_profile = false;
    ++binding_revision;
    try {
        const auto text = ReadGame();
        if (!MacPreferences::ValidProfile(text, title)) return std::nullopt;
        const Model game(text);
        const auto controls = game.Controls(Settings::values.current_input_profile);
        const auto layout = MacPreferences::ReadLayout(MacPreferences::Ini(text));
        Settings::ApplyInputProfile(controls);
        Settings::values.use_cpu_jit = game.backend == "jit";
        setenv("CARA_CPU_BACKEND", game.backend.c_str(), 1);
        ApplyLayout(layout);
        has_profile = true;
        return game.play;
    } catch (const std::exception& ex) {
        SDL_Log("Using global settings for this title: %s", ex.what());
        return std::nullopt;
    }
}
std::optional<PlaySettings> TakeSavedPlaySettings(){return std::exchange(saved_play_settings,std::nullopt);}
unsigned BindingRevision() { return binding_revision; }
std::string SwapBinding() {
    Cara::MacPreferences::Ini ini(Read(has_profile ? GamePath() : ConfigPath()));
    return ini.Get("Controls","swap_screens",Cara::MacPreferences::Keyboard(SDL_SCANCODE_TAB));
}
bool TakePreferencesClosed(){return std::exchange(preferences_closed,false);}
std::string PickGame() {
    NSOpenPanel* panel=[NSOpenPanel openPanel];
    panel.title=@"Open Nintendo 3DS Game";
    panel.prompt=@"Open";
    panel.canChooseDirectories=NO;
    panel.allowsMultipleSelection=NO;
    panel.allowedFileTypes=@[@"3ds",@"cia",@"z3ds",@"zcci",@"7z",@"zip",@"cci",@"cxi",@"app",@"3dsx",@"elf",@"axf"];
    if ([panel runModal]!=NSModalResponseOK || !panel.URL.isFileURL) return {};
    if ([panel.URL.pathExtension.lowercaseString isEqual:@"7z"]) {
        NSAlert* alert=[[[NSAlert alloc] init] autorelease];
        alert.messageText=@"Open 7z archive?";
        alert.informativeText=@"Games in 7z archives can take longer to start or load a scene. For faster loading, open the extracted cartridge file.";
        [alert addButtonWithTitle:@"Open Game"];
        [[alert addButtonWithTitle:@"Cancel"] setKeyEquivalent:@"\e"];
        if ([alert runModal]!=NSAlertFirstButtonReturn) return {};
    }
    return panel.URL.fileSystemRepresentation;
}
bool HandleStartupOpen(){if(!welcome_window)return false;const auto rom=PickGame();if(!rom.empty()){startup_rom=rom;FinishLibrary();}return true;}
void ShowPreferences(){
 if(settings_window){[settings_window makeKeyAndOrderFront:nil];return;}
 @autoreleasepool{try{auto* a=BuildPreferences();if(auto* k=InputCommon::GetKeyboard())k->ReleaseAllKeys();
  a->key_monitor=[NSEvent addLocalMonitorForEventsMatchingMask:NSEventMaskKeyDown|NSEventMaskFlagsChanged handler:^NSEvent*(NSEvent* e){
   return [a handleKey:e];
  }];
  a->timer=[NSTimer scheduledTimerWithTimeInterval:.02 target:a selector:@selector(tick:) userInfo:nil repeats:YES];[[NSRunLoop mainRunLoop]addTimer:a->timer forMode:NSModalPanelRunLoopMode];
  [settings_window makeKeyAndOrderFront:nil];[NSApp runModalForWindow:settings_window];CleanupPreferences(a);
  preferences_closed = true;
 }catch(const std::exception& e){Alert(@"Settings unavailable",Text(e.what()));}}
}
std::string Welcome(){
 @autoreleasepool{
 startup_rom.clear();auto* a=[[CaraWelcomeActions alloc]init];welcome_window=[[NSWindow alloc]initWithContentRect:NSMakeRect(0,0,600,400) styleMask:NSWindowStyleMaskTitled|NSWindowStyleMaskClosable|NSWindowStyleMaskMiniaturizable backing:NSBackingStoreBuffered defer:NO];welcome_window.title=@"Cara";welcome_window.releasedWhenClosed=NO;welcome_window.delegate=a;
 BuildLibrary(welcome_window, ^(NSURL* url) {
     startup_rom=url.fileSystemRepresentation;
     FinishLibrary();
 });
 NativeGameMenu::Install();[welcome_window center];[welcome_window makeKeyAndOrderFront:nil];[NSApp activateIgnoringOtherApps:YES];StartLibrarySaveSync();[NSApp run];StopLibrarySaveSync();[welcome_window close];[welcome_window release];welcome_window=nil;[a release];return startup_rom;
 }
}
int SelfTest(const std::string& out){
 @autoreleasepool{try{
  const auto require=[](bool ok,const char* what){if(!ok)throw std::runtime_error(what);};
  const auto snapshot=[&](NSWindow* window,const char* name){
   [window displayIfNeeded];auto* view=window.contentView;
   auto* image=[view bitmapImageRepForCachingDisplayInRect:view.bounds];
   [view cacheDisplayInRect:view.bounds toBitmapImageRep:image];
   require([[image representationUsingType:NSBitmapImageFileTypePNG properties:@{}]
       writeToFile:Text(out+"/"+name) atomically:YES],"view snapshot failed");
  };
  auto* a=BuildPreferences();[settings_window makeKeyAndOrderFront:nil];
  require(a->engine.numberOfItems==3,"CPU choices missing");
  require([a->engine itemAtIndex:1].enabled==MacPreferences::JitAvailable(),"JIT availability mismatch");
  [a->engine selectItemAtIndex:MacPreferences::JitAvailable()?1:0];
  require(a->mode.numberOfItems==2&&a->scale.numberOfItems==3,"play and scaling choices missing");
  snapshot(settings_window,"settings.png");
  [a->mode selectItemAtIndex:1];[a changePlayOption:a->mode];
  a->fixedClock.state=NSControlStateValueOn;[a changePlayOption:a->fixedClock];
  a->guestClock.integerValue=155;[a changePlayOption:a->guestClock];
  a->limitSpeed.state=NSControlStateValueOn;[a changePlayOption:a->limitSpeed];
  a->maximumSpeed.integerValue=125;[a changePlayOption:a->maximumSpeed];
  [a->mode selectItemAtIndex:0];[a changePlayOption:a->mode];
  require(!a->fixedClock.enabled && a->fixedClock.state==NSControlStateValueOn &&
          !a->guestClock.enabled && a->guestClock.integerValue==100 && !a->maximumSpeed.enabled &&
          a->maximumSpeed.integerValue==100 && !a->frameSkip.enabled,"Accuracy controls not locked");
  [a->mode selectItemAtIndex:1];[a changePlayOption:a->mode];
  require(a->guestClock.enabled && a->maximumSpeed.enabled && a->guestClock.integerValue==155 &&
          a->maximumSpeed.integerValue==125,"Performance did not restore saved tuning");
  [a selectSettingsTab:a->tab_buttons[1]];
  require(a->tab_buttons[0].state==NSControlStateValueOff &&
          a->tab_buttons[1].state==NSControlStateValueOn,"Display tab selection failed");
  [a->renderScale selectItemAtIndex:3]; [a changePlayOption:a->renderScale];
  a->customTextures.state=NSControlStateValueOn; [a changePlayOption:a->customTextures];
  [a->scale selectItemWithTag:static_cast<NSInteger>(DisplayScale::Lossless4x)];[a changePlayOption:a->scale];
  snapshot(settings_window,"display.png");
#ifdef CARA_MAC_ATLAS_PIPELINE
  [a selectSettingsTab:a->tab_buttons[3]];
  require(a->tab_buttons[3].state==NSControlStateValueOn && a->predictiveShaders,
          "Shaders tab missing");
  [a->predictiveShaders selectItemAtIndex:0];
  [a changePlayOption:a->predictiveShaders];
  require(a->model->play.predictive_shaders == ShaderPrediction::Automatic &&
          !a->model->play.UsePredictiveShaders(),"unqualified Mac enabled automatic prediction");
  [a->predictiveShaders selectItemAtIndex:1];
  [a changePlayOption:a->predictiveShaders];
  snapshot(settings_window,"shaders.png");
#endif
  [a selectSettingsTab:a->tab_buttons[2]];
  require(a->tab_buttons[1].state==NSControlStateValueOff &&
          a->tab_buttons[2].state==NSControlStateValueOn,"Controls tab selection failed");
  [a->table selectRowIndexes:[NSIndexSet indexSetWithIndex:0] byExtendingSelection:NO];[a change:nil];
  NSEvent* key=[NSEvent keyEventWithType:NSEventTypeKeyDown location:NSZeroPoint modifierFlags:0
      timestamp:0 windowNumber:settings_window.windowNumber context:nil characters:@"q"
      charactersIgnoringModifiers:@"q" isARepeat:NO keyCode:12];
  require([a handleKey:key]==nil && a->model->buttons[0].value==MacPreferences::Keyboard(SDL_SCANCODE_Q),"keyboard capture failed");
  const int index=SDL_JoystickAttachVirtual(SDL_JOYSTICK_TYPE_GAMECONTROLLER,2,2,0);
  require(index>=0,"SDL virtual controller unavailable");
  SDL_Joystick* joystick=SDL_JoystickOpen(index);require(joystick!=nullptr,"virtual controller open failed");
  SDL_PumpEvents();
  [a->table selectRowIndexes:[NSIndexSet indexSetWithIndex:1] byExtendingSelection:NO];[a change:nil];
  require(SDL_JoystickSetVirtualButton(joystick,0,1)==0,"virtual button down failed");
  SDL_JoystickUpdate();[a tick:nil];
  require(SDL_JoystickSetVirtualButton(joystick,0,0)==0,"virtual button release failed");
  SDL_JoystickUpdate();[a tick:nil];
  require(Common::ParamPackage(a->model->buttons[1].value).Get("engine","")=="sdl","controller button capture failed");
  require(a->model->buttons.back().key=="swap_screens","swap binding missing");
  [a->table selectRowIndexes:[NSIndexSet indexSetWithIndex:a->model->buttons.size()-1] byExtendingSelection:NO];[a change:nil];
  require(SDL_JoystickSetVirtualButton(joystick,1,1)==0,"swap button down failed");
  SDL_JoystickUpdate();[a tick:nil];
  require(SDL_JoystickSetVirtualButton(joystick,1,0)==0,"swap button up failed");
  SDL_JoystickUpdate();[a tick:nil];
  const auto swap=a->model->buttons.back().value;
  require(Common::ParamPackage(swap).Get("button",-1)==1,"swap controller capture failed");
  [a->table selectRowIndexes:[NSIndexSet indexSetWithIndex:a->model->buttons.size()+4] byExtendingSelection:NO];[a change:nil];
  require(SDL_JoystickSetVirtualAxis(joystick,0,26000)==0,"virtual axis X failed");
  SDL_JoystickUpdate();[a tick:nil];
  require(SDL_JoystickSetVirtualAxis(joystick,1,26000)==0,"virtual axis Y failed");
  SDL_JoystickUpdate();[a tick:nil];
  require(a->model->analogs[0].use_controller,"controller stick capture failed");
  const auto button=a->model->buttons[1].value,analog=a->model->analogs[0].controller;
  SDL_JoystickClose(joystick);SDL_JoystickDetachVirtual(index);SDL_PumpEvents();
  snapshot(settings_window,"controls.png");
  const bool cpu_before=Settings::values.use_cpu_jit;
  auto* save_timer=[NSTimer timerWithTimeInterval:.05 repeats:NO block:^(NSTimer*){[a save:nil];}];
  [[NSRunLoop mainRunLoop]addTimer:save_timer forMode:NSModalPanelRunLoopMode];
  require([NSApp runModalForWindow:settings_window]==NSModalResponseOK,"actual Save action failed");
  require(Settings::values.current_input_profile.buttons[Settings::NativeButton::B]==button,"Save did not update live input profile");
  require(Settings::values.use_cpu_jit==cpu_before,"Control Save changed running CPU choice");
  Model saved(Read(ConfigPath()));require(saved.buttons[0].value==MacPreferences::Keyboard(SDL_SCANCODE_Q)
      &&saved.buttons[1].value==button&&saved.analogs[0].controller==analog,"binding persistence failed");
  require(SwapBinding()==swap,"swap controller persistence failed");
  require(saved.backend==(MacPreferences::JitAvailable()?"jit":"fastinterp"),"backend persistence failed");
#ifdef CARA_MAC_ATLAS_PIPELINE
  require(saved.play.UsePredictiveShaders(),"shader prediction setting did not persist");
#endif
  require(saved.play.guest_clock_percent==155 && saved.play.maximum_speed_percent==125 &&
          saved.play.render_scale==4 && saved.play.custom_textures && saved.play.display_scale==DisplayScale::Lossless4x,
          "play settings persistence failed");
  const auto applied = TakeSavedPlaySettings();
  require(applied && *applied==saved.play,"Save did not publish the runtime play settings");
  CleanupPreferences(a);
  const auto before_cancel=Read(ConfigPath());a=BuildPreferences();[a reset:nil];
  require(a->model->play==saved.play,"control reset changed play settings");
  [a restorePlayTuning:nil];
  require(a->model->play.guest_clock_percent==100 && a->model->play.maximum_speed_percent==100 &&
          a->model->play.display_scale==saved.play.display_scale,"reset tuning changed display settings");
  auto* cancel_timer=[NSTimer timerWithTimeInterval:.05 repeats:NO block:^(NSTimer*){[a cancel:nil];}];
  [[NSRunLoop mainRunLoop]addTimer:cancel_timer forMode:NSModalPanelRunLoopMode];
  [NSApp runModalForWindow:settings_window];CleanupPreferences(a);
  require(Read(ConfigPath())==before_cancel && !TakeSavedPlaySettings(),"Cancel changed settings");
  constexpr u64 test_title = 0x000400000fff0100ULL;
  require(!ActivateGameSettings(test_title),"new game did not inherit globals");
  a=BuildPreferences();
  [a reset:nil];
  [a->arrangement selectItemAtIndex:2];
  a->instantResume.state=NSControlStateValueOff;[a changePlayOption:a->instantResume];
  Desktop::screens.x=.25;
  Desktop::screens.percent=34;
  const auto sample = MacPreferences::SaveProfile(*a->model,test_title,Desktop::screens);
  require(MacPreferences::ValidProfile(sample,test_title),"invalid profile serialization");
  auto* game_timer=[NSTimer timerWithTimeInterval:.05 repeats:NO block:^(NSTimer*){[a save:nil];}];
  [[NSRunLoop mainRunLoop]addTimer:game_timer forMode:NSModalPanelRunLoopMode];
  require([NSApp runModalForWindow:settings_window]==NSModalResponseOK,"game settings save failed");
  CleanupPreferences(a);
  const auto profile=ReadGame();
  require(!MacPreferences::ValidProfile(profile,test_title+1) &&
          !MacPreferences::ValidProfile(profile.substr(0,profile.size()/2),test_title),
          "foreign or incomplete settings accepted");
  require(Read(ConfigPath())==before_cancel && !ActivateGameSettings(test_title+1) && ReadGame().empty(),
          "game settings leaked across titles");
  ApplyLayout({});
  const auto restored=ActivateGameSettings(test_title);
  require(restored && !restored->instant_resume && restored->guest_clock_percent==155 &&
          restored->render_scale==4 && restored->custom_textures && Desktop::screens.mode==Desktop::Mode::Pip &&
          Desktop::screens.x==.25 && Desktop::screens.percent==34 &&
          SwapBinding()==MacPreferences::Keyboard(SDL_SCANCODE_TAB),"game settings restore failed");
  InheritGlobal(profile);
  require(ReadGame().empty() && Read(ConfigPath())==before_cancel && SwapBinding()==swap &&
          TakeSavedPlaySettings()==saved.play,"global reset failed");
  active_title=0;
  __block bool about_in_front=false;
  auto* welcome_timer=[NSTimer timerWithTimeInterval:.1 repeats:NO block:^(NSTimer*){
      snapshot(welcome_window,"welcome.png");
      [NSApp orderFrontStandardAboutPanel:nil];
      [[NSRunLoop mainRunLoop]addTimer:[NSTimer timerWithTimeInterval:.25 repeats:NO block:^(NSTimer*){
      [NSApp updateWindows];
      NSWindow* about=NSApp.keyWindow;
      about_in_front=[about isKindOfClass:NSPanel.class] && about!=welcome_window && !NSApp.modalWindow && about.isVisible;
      if (about && about!=welcome_window) [about close];
      FinishLibrary();}] forMode:NSDefaultRunLoopMode];}];
  [[NSRunLoop mainRunLoop]addTimer:welcome_timer forMode:NSDefaultRunLoopMode];
  require(Welcome().empty(),"Welcome automatically selected a game");
  require(about_in_front,"About panel blocked by library");
  std::ofstream(out+"/ui-result.json")<<"{\"settings_window\":true,\"keyboard_capture\":true,\"virtual_controller_button\":true,\"virtual_controller_stick\":true,\"live_profile_updated\":true,\"cpu_choice_unchanged\":true,\"save_roundtrip\":true,\"play_controls_locked_and_restored\":true,\"display_scale_saved\":true,\"cancel_unchanged\":true,\"about_in_front\":true,\"welcome_empty\":true,\"per_game_settings\":true,\"jit_available\":"<<(MacPreferences::JitAvailable()?"true":"false")<<",\"game_loaded\":false}\n";
  return 0;
 }catch(const std::exception& e){std::ofstream(out+"/ui-error.txt")<<e.what();return 1;}}
}
}
