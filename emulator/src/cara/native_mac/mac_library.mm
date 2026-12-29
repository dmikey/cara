// SPDX-License-Identifier: GPL-2.0-or-later
#import "cara/native_mac/mac_library.h"
#include "cara/native_mac/mac_save_sync.h"
#import "cara/native_mac/mac_preferences_ui.h"
#import "cara/native_mac/MacArt.h"
#import "ios/game_compatibility.h"
#import "ios/game_report.h"
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>
// On case-insensitive volumes Cara's network/network.h shadows the
// Network umbrella header used by newer WebKit SDKs.
#if __has_include(<Network/proxy_config.h>)
#import <Network/proxy_config.h>
#endif
#import <WebKit/WebKit.h>

namespace {
NSURL* LibraryFile() {
    const char* root = getenv("CARA_USER_DIR");
    if (!root || root[0] != '/') return nil;
    return [[NSURL fileURLWithFileSystemRepresentation:root isDirectory:YES relativeToURL:nil]
        URLByAppendingPathComponent:@"MacLibrary.plist"];
}

NSMutableDictionary* ReadLibrary() {
    NSDictionary* raw = [NSDictionary dictionaryWithContentsOfURL:LibraryFile() error:nil];
    NSMutableDictionary* library = [NSMutableDictionary dictionary];
    for (NSString* path in raw) {
        if ([path isAbsolutePath] && [raw[path] isKindOfClass:NSDictionary.class])
            library[path] = raw[path];
    }
    return library;
}

BOOL SaveLibrary(NSDictionary* library) {
    NSURL* url = LibraryFile();
    if (!url) return NO;
    [NSFileManager.defaultManager createDirectoryAtURL:url.URLByDeletingLastPathComponent
                         withIntermediateDirectories:YES attributes:nil error:nil];
    // XML plists round dates to seconds and invalidate freshly checked files.
    NSData* data = [NSPropertyListSerialization dataWithPropertyList:library
        format:NSPropertyListBinaryFormat_v1_0 options:0 error:nil];
    return [data writeToURL:url options:NSDataWritingAtomic error:nil];
}

NSDictionary* Attributes(NSString* path) {
    return [NSFileManager.defaultManager attributesOfItemAtPath:path error:nil];
}

void Identify(NSMutableDictionary* entry, NSDictionary* attributes, uint64_t title) {
    [entry removeObjectsForKeys:@[@"titleID", @"romModified", @"romSize"]];
    if (title && attributes.fileModificationDate && attributes.fileSize) {
        entry[@"titleID"] = [NSString stringWithFormat:@"%016llX",(unsigned long long)title];
        entry[@"romModified"] = attributes.fileModificationDate;
        entry[@"romSize"] = @(attributes.fileSize);
    }
}

NSString* GameTitle(NSString* path) {
    return path.lastPathComponent.stringByDeletingPathExtension;
}

NSTextField* Label(NSString* text, CGFloat size, NSFontWeight weight) {
    NSTextField* field = [NSTextField wrappingLabelWithString:text];
    field.font = [NSFont systemFontOfSize:size weight:weight];
    field.selectable = NO;
    return field;
}

NSArray* GameTypes() {
    return @[@"3ds",@"cia",@"z3ds",@"zcci",@"7z",@"zip",@"cci",@"cxi",@"app",@"3dsx",@"elf",@"axf"];
}

void Notice(NSString* title, NSString* message) {
    NSAlert* alert = [NSAlert new];
    alert.messageText = title;
    alert.informativeText = message;
    [alert runModal];
}
}

void Cara::MacUI::RecordLibraryOpen(const char* path, std::uint64_t title) {
    @autoreleasepool {
        NSString* key = [NSURL fileURLWithFileSystemRepresentation:path isDirectory:NO
                                                   relativeToURL:nil].URLByStandardizingPath.path;
        NSMutableDictionary* library = ReadLibrary();
        NSMutableDictionary* entry = [library[key] mutableCopy] ?: [NSMutableDictionary dictionary];
        Identify(entry, Attributes(key), title);
        entry[@"played"] = NSDate.date;
        library[key] = entry;
        if (!SaveLibrary(library)) NSLog(@"Cara could not update the recent games list.");
    }
}

@interface CaraLibraryClip : NSClipView
@end
@implementation CaraLibraryClip
- (BOOL)isFlipped { return YES; }
@end

@interface CaraGameTile : NSCollectionViewItem
@property(copy) NSString* path;
@property(strong) NSImageView* cover;
@property(strong) NSTextField* caption;
@property(strong) NSTextField* star;
@property(copy) void (^openGame)(void);
@end

@implementation CaraGameTile
- (void)loadView {
    self.view = [[NSView alloc] initWithFrame:NSMakeRect(0,0,150,184)];
    self.view.wantsLayer = YES;
    self.view.layer.cornerRadius = 12;
    self.view.layer.borderColor = NSColor.controlAccentColor.CGColor;
    self.cover = [[NSImageView alloc] initWithFrame:NSMakeRect(7,44,136,134)];
    self.cover.imageScaling = NSImageScaleProportionallyUpOrDown;
    self.caption = Label(@"",12,NSFontWeightMedium);
    self.caption.frame = NSMakeRect(8,5,134,34);
    self.caption.maximumNumberOfLines = 2;
    self.caption.alignment = NSTextAlignmentCenter;
    self.caption.lineBreakMode = NSLineBreakByTruncatingTail;
    self.star = Label(@"★",16,NSFontWeightBold);
    self.star.textColor = NSColor.systemOrangeColor;
    self.star.frame = NSMakeRect(121,155,24,24);
    [self.view addSubview:self.cover];
    [self.view addSubview:self.caption];
    [self.view addSubview:self.star];
    NSClickGestureRecognizer* doubleClick = [[NSClickGestureRecognizer alloc] initWithTarget:self action:@selector(launch:)];
    doubleClick.numberOfClicksRequired = 2;
    [self.view addGestureRecognizer:doubleClick];
}
- (void)launch:(id)sender { if (self.openGame) self.openGame(); }
- (void)setSelected:(BOOL)selected {
    [super setSelected:selected];
    self.view.layer.borderWidth = selected ? 2 : 0;
    self.view.layer.backgroundColor = selected ?
        [NSColor.controlAccentColor colorWithAlphaComponent:.09].CGColor : NSColor.controlBackgroundColor.CGColor;
}
@end

@interface CaraReportWindow : NSWindowController<WKUIDelegate,WKNavigationDelegate>
@end
@implementation CaraReportWindow
- (instancetype)initWithReport:(NSURL*)url {
    NSWindow* panel=[[NSWindow alloc] initWithContentRect:NSMakeRect(0,0,600,680)
        styleMask:NSWindowStyleMaskTitled|NSWindowStyleMaskClosable|NSWindowStyleMaskResizable
        backing:NSBackingStoreBuffered defer:NO];
    if ((self=[super initWithWindow:panel])) {
        panel.title=@"Report a problem";
        panel.minSize=NSMakeSize(340,410);
        [panel center];
        WKWebViewConfiguration* config=[WKWebViewConfiguration new];
        config.websiteDataStore=WKWebsiteDataStore.nonPersistentDataStore;
        WKWebView* web=[[WKWebView alloc] initWithFrame:panel.contentView.bounds configuration:config];
        web.UIDelegate=self;
        web.navigationDelegate=self;
        panel.contentView=web;
        [web loadRequest:[NSURLRequest requestWithURL:url]];
    }
    return self;
}
- (void)webView:(WKWebView*)web decidePolicyForNavigationAction:(WKNavigationAction*)action
    decisionHandler:(void (^)(WKNavigationActionPolicy))decision {
    NSURL* url=action.request.URL;
    BOOL allowed=[url.scheme isEqual:@"https"] && [url.host isEqual:@"carareports.therad.ninja"] && !url.port;
    decision(allowed ? WKNavigationActionPolicyAllow : WKNavigationActionPolicyCancel);
}
- (void)webView:(WKWebView*)web runOpenPanelWithParameters:(WKOpenPanelParameters*)params
    initiatedByFrame:(WKFrameInfo*)frame completionHandler:(void (^)(NSArray<NSURL*>*))completion {
    NSOpenPanel* picker=[NSOpenPanel openPanel];
    picker.allowedContentTypes=@[UTTypePNG,UTTypeJPEG,UTTypeWebP];
    [picker beginSheetModalForWindow:self.window completionHandler:^(NSModalResponse result) {
        completion(result==NSModalResponseOK ? picker.URLs : nil);
    }];
}
- (void)webView:(WKWebView*)web didFailProvisionalNavigation:(WKNavigation*)nav withError:(NSError*)error {
    if (error.code!=NSURLErrorCancelled) Notice(@"Couldn’t open reports",@"Check your connection and try again.");
}
@end

@interface CaraMacLibrary : NSView<NSCollectionViewDataSource, NSCollectionViewDelegate, NSSearchFieldDelegate>
@property(strong) NSMutableDictionary* entries;
@property(strong) NSArray<NSString*>* visible;
@property(copy) NSString* selected;
@property(copy) void (^play)(NSURL*);
@property(strong) NSCollectionView* grid;
@property(strong) NSSearchField* search;
@property(strong) NSSegmentedControl* filters;
@property(strong) NSStackView* detail;
@property(strong) NSTextField* empty;
@property(strong) NSTextField* count;
@property(strong) NSScrollView* scroll;
@property(strong) NSScrollView* inspector;
@property(strong) CaraReportWindow* reportWindow;
@property(strong) NSButton* add;
@property(strong) NSButton* settings;
@property(strong) NSButton* direct;
@property(strong) NSButton* syncButton;
@property NSUInteger generation;
@end

@implementation CaraMacLibrary
- (NSButton*)button:(NSString*)name action:(SEL)action {
    return [NSButton buttonWithTitle:name target:self action:action];
}
- (instancetype)initWithFrame:(NSRect)frame {
    if (!(self=[super initWithFrame:frame])) return nil;
    self.entries = ReadLibrary();
    self.count = Label(@"Library",24,NSFontWeightBold);
    self.search = [NSSearchField new];
    self.search.placeholderString = @"Search games";
    self.search.delegate = self;
    self.filters = [NSSegmentedControl segmentedControlWithLabels:@[@"All",@"Favorites",@"Recent"]
        trackingMode:NSSegmentSwitchTrackingSelectOne target:self action:@selector(filter:)];
    self.filters.selectedSegment = 0;
    self.add = [self button:@"Add Games…" action:@selector(addGames:)];
    self.settings = [self button:@"Settings…" action:@selector(preferences:)];
    self.syncButton = [self button:@"Save Sync…" action:@selector(syncSaves:)];
    self.direct = [self button:@"Open Game…" action:@selector(open:)];
    self.grid = [NSCollectionView new];
    NSCollectionViewFlowLayout* flow = [NSCollectionViewFlowLayout new];
    flow.itemSize = NSMakeSize(150,184);
    flow.minimumInteritemSpacing = 12;
    flow.minimumLineSpacing = 16;
    flow.sectionInset = NSEdgeInsetsMake(10,12,16,12);
    self.grid.collectionViewLayout = flow;
    self.grid.selectable = YES;
    self.grid.allowsMultipleSelection = NO;
    self.grid.delegate = self;
    self.grid.dataSource = self;
    self.grid.backgroundColors = @[NSColor.windowBackgroundColor];
    [self.grid registerClass:CaraGameTile.class forItemWithIdentifier:@"cover"];
    self.scroll = [NSScrollView new];
    self.scroll.hasVerticalScroller = YES;
    self.scroll.documentView = self.grid;
    self.empty = Label(@"",15,NSFontWeightMedium);
    self.empty.textColor = NSColor.secondaryLabelColor;
    self.empty.alignment = NSTextAlignmentCenter;
    self.inspector = [NSScrollView new];
    self.inspector.contentView = [CaraLibraryClip new];
    self.inspector.hasVerticalScroller = YES;
    self.inspector.drawsBackground = NO;
    for (NSView* view in @[self.count,self.filters,self.search,self.syncButton,self.add,self.direct,self.settings,
                           self.scroll,self.empty,self.inspector]) [self addSubview:view];
    self.wantsLayer=YES;
    [self reload];
    return self;
}
- (void)layout {
    [super layout];
    self.layer.backgroundColor=NSColor.windowBackgroundColor.CGColor;
    CGFloat w = NSWidth(self.bounds), h = NSHeight(self.bounds);
    self.count.frame = NSMakeRect(24,h-51,280,34);
    self.filters.frame = NSMakeRect(20,h-92,225,30);
    self.search.frame = NSMakeRect(265,h-91,w-601,26);
    self.syncButton.frame = NSMakeRect(w-552,h-54,124,36);
    self.add.frame = NSMakeRect(w-282,h-54,126,36);
    self.direct.frame = NSMakeRect(w-420,h-54,135,36);
    self.settings.frame = NSMakeRect(w-146,h-54,122,36);
    self.scroll.frame = NSMakeRect(8,12,w-335,h-114);
    self.inspector.frame = NSMakeRect(w-310,18,300,h-94);
    self.empty.frame = NSMakeRect(24,(h-125)/2,w-370,68);
}
- (void)controlTextDidChange:(NSNotification*)note { [self reload]; }
- (void)filter:(id)sender { [self reload]; }
- (void)open:(id)sender { Cara::MacUI::HandleStartupOpen(); }
- (void)syncSaves:(id)sender { Cara::MacUI::ShowSaveSync(); }
- (void)preferences:(id)sender { Cara::MacUI::ShowPreferences(); }
- (void)reload {
    ++_generation;
    NSMutableArray* games = [NSMutableArray array];
    NSInteger tab = self.filters.selectedSegment;
    for (NSString* path in self.entries) {
        NSDictionary* item=self.entries[path];
        if (tab==1 && ![item[@"favorite"] boolValue]) continue;
        if (tab==2 && !item[@"played"]) continue;
        if (self.search.stringValue.length && ![GameTitle(path) localizedStandardContainsString:self.search.stringValue]) continue;
        [games addObject:path];
    }
    [games sortUsingComparator:^NSComparisonResult(NSString* a,NSString* b) {
        if (tab==2) {
            NSComparisonResult order=[self.entries[b][@"played"] compare:self.entries[a][@"played"]];
            if (order!=NSOrderedSame) return order;
        }
        return [GameTitle(a) localizedStandardCompare:GameTitle(b)];
    }];
    self.visible = games;
    self.count.stringValue = [NSString stringWithFormat:@"Library  ·  %lu",(unsigned long)games.count];
    self.empty.hidden = games.count != 0;
    self.empty.stringValue = self.entries.count ? @"No games match this view." :
        @"Your library starts here.\nAdd games or choose a folder. Files stay where they are.";
    [self.grid reloadData];
    if (![games containsObject:self.selected]) self.selected = games.firstObject;
    if (self.selected) self.grid.selectionIndexPaths = [NSSet setWithObject:
        [NSIndexPath indexPathForItem:[games indexOfObject:self.selected] inSection:0]];
    [self showDetails];
}
- (NSInteger)collectionView:(NSCollectionView*)view numberOfItemsInSection:(NSInteger)section {
    return self.visible.count;
}
- (NSCollectionViewItem*)collectionView:(NSCollectionView*)view itemForRepresentedObjectAtIndexPath:(NSIndexPath*)index {
    CaraGameTile* item = [view makeItemWithIdentifier:@"cover" forIndexPath:index];
    NSString* path=self.visible[index.item];
    item.path=path;
    item.caption.stringValue=GameTitle(path);
    item.view.toolTip=path;
    item.star.hidden=![self.entries[path][@"favorite"] boolValue];
    item.cover.image=[NSImage imageWithSystemSymbolName:@"gamecontroller" accessibilityDescription:@"Game"];
    __weak CaraGameTile* weakItem=item;
    __weak CaraMacLibrary* owner=self;
    item.openGame=^{ [owner start:path]; };
    NSUInteger generation=self.generation;
    CaraMacCover([NSURL fileURLWithPath:path], ^(NSImage* image) {
        CaraGameTile* tile=weakItem;
        if (image && owner.generation==generation && [tile.path isEqual:path]) tile.cover.image=image;
    });
    return item;
}
- (void)collectionView:(NSCollectionView*)grid didSelectItemsAtIndexPaths:(NSSet<NSIndexPath*>*)indices {
    if (!indices.count || indices.anyObject.item>=self.visible.count) return;
    self.selected=self.visible[indices.anyObject.item];
    [self showDetails];
}
- (void)showDetails {
    NSString* path = self.selected;
    NSStackView* detail = [NSStackView stackViewWithViews:@[]];
    detail.orientation=NSUserInterfaceLayoutOrientationVertical;
    detail.alignment=NSLayoutAttributeLeading;
    detail.spacing=10;
    detail.edgeInsets=NSEdgeInsetsMake(14,10,20,10);
    void (^line)(NSString*,CGFloat,NSFontWeight) = ^(NSString* text,CGFloat size,NSFontWeight weight) {
        NSTextField* label=Label(text,size,weight);
        if (size<13) label.textColor=NSColor.secondaryLabelColor;
        label.preferredMaxLayoutWidth=254;
        [detail addArrangedSubview:label];
        [label.widthAnchor constraintEqualToConstant:254].active=YES;
    };
    if (path) {
        NSDictionary* entry=self.entries[path];
        NSDictionary* attributes=Attributes(path);
        NSString* key=CaraCurrentTitleID(entry,attributes.fileModificationDate,attributes.fileSize);
        line(GameTitle(path),19,NSFontWeightSemibold);
        line(attributes ? [NSString stringWithFormat:@"%@  ·  %@",
             path.pathExtension.uppercaseString,
             [NSByteCountFormatter stringFromByteCount:attributes.fileSize countStyle:NSByteCountFormatterCountStyleFile]]
             : @"File unavailable. Reconnect its drive or add the game again.",12,NSFontWeightRegular);
        NSButton* play=[self button:@"Play" action:@selector(launch:)];
        play.keyEquivalent=@"\r";
        play.enabled=attributes!=nil;
        [detail addArrangedSubview:play];
        [play.widthAnchor constraintEqualToConstant:254].active=YES;
        NSButton* check=[self button:@"Check File" action:@selector(check:)];
        NSPopUpButton* options=[[NSPopUpButton alloc] initWithFrame:NSZeroRect pullsDown:YES];
        [options addItemWithTitle:@"Options"];
        [options addItemWithTitle:[entry[@"favorite"] boolValue] ? @"Remove from Favorites" : @"Add to Favorites"];
        [options addItemsWithTitles:@[@"Choose Cover…",@"Reset Cover",@"Show in Finder",@"Remove from Library"]];
        options.target=self;
        options.action=@selector(option:);
        NSStackView* actions=[NSStackView stackViewWithViews:@[check,options]];
        [detail addArrangedSubview:actions];
        [actions.widthAnchor constraintEqualToConstant:254].active=YES;
        line(@"Compatibility",15,NSFontWeightSemibold);
        NSDictionary* verdict=CaraPlayerReport(key);
        line(verdict[@"title"] ?: (key ? @"Not tested yet" : @"Choose Check File to identify this game."),13,NSFontWeightMedium);
        if (verdict[@"subtitle"]) line(verdict[@"subtitle"],12,NSFontWeightRegular);
        NSButton* report=[self button:@"Report a problem…" action:@selector(reportGame:)];
        report.identifier=key;
        [detail addArrangedSubview:report];
    } else {
        line(@"Game details",18,NSFontWeightSemibold);
        line(@"Select a game to check its file, view test results or choose a custom cover.",13,NSFontWeightRegular);
    }
    detail.frame=NSMakeRect(0,0,274,detail.fittingSize.height);
    self.inspector.documentView=detail;
    [detail scrollPoint:NSMakePoint(0,detail.isFlipped ? 0 : NSHeight(detail.bounds))];
}
- (void)reportGame:(NSButton*)sender {
    NSString* platform=[@"Mac · " stringByAppendingString:NSProcessInfo.processInfo.operatingSystemVersionString];
    if (!self.reportWindow.window.isVisible)
        self.reportWindow=[[CaraReportWindow alloc] initWithReport:CaraReportURL(sender.identifier,platform)];
    [self.reportWindow showWindow:self];
}
- (void)start:(NSString*)path {
    if (!path || !self.entries[path]) return;
    if ([path.pathExtension.lowercaseString isEqual:@"7z"]) {
        NSAlert* alert=[NSAlert new];
        alert.messageText=@"Open 7z archive?";
        alert.informativeText=@"Games in 7z archives can take longer to open. For faster loading, open the extracted cartridge file.";
        [alert addButtonWithTitle:@"Open Game"];
        [alert addButtonWithTitle:@"Cancel"];
        if (alert.runModal!=NSAlertFirstButtonReturn) return;
    }
    self.play([NSURL fileURLWithPath:path]);
}
- (void)launch:(id)sender { [self start:self.selected]; }
- (void)save {
    if (!SaveLibrary(self.entries)) Notice(@"Library changes could not be saved",
        @"Check available space and access to the Cara data folder.");
    [self reload];
}
- (void)addGames:(id)sender {
    NSOpenPanel* panel=NSOpenPanel.openPanel;
    panel.title=@"Add games or a folder";
    panel.message=@"Cara remembers file locations. It checks the top level of each selected folder.";
    panel.canChooseDirectories=YES;
    panel.allowsMultipleSelection=YES;
    NSMutableArray* types = [NSMutableArray arrayWithObject:UTTypeFolder];
    for (NSString* ext in GameTypes()) {
        UTType* type = [UTType typeWithFilenameExtension:ext];
        if (type) [types addObject:type];
    }
    panel.allowedContentTypes=types;
    panel.prompt=@"Add";
    if (panel.runModal!=NSModalResponseOK) return;
    NSMutableArray* files=[NSMutableArray array];
    for (NSURL* url in panel.URLs) {
        if (!url.hasDirectoryPath) [files addObject:url];
        else {
            NSError* error=nil;
            NSArray* items=[NSFileManager.defaultManager contentsOfDirectoryAtURL:url
                includingPropertiesForKeys:@[NSURLIsRegularFileKey] options:NSDirectoryEnumerationSkipsHiddenFiles error:&error];
            if (!items) { Notice(@"Folder unavailable",error.localizedDescription); continue; }
            [files addObjectsFromArray:items];
        }
    }
    NSString* first=nil;
    for (NSURL* url in files) {
        NSNumber* regular=nil;
        if (![GameTypes() containsObject:url.pathExtension.lowercaseString] ||
            ![url getResourceValue:&regular forKey:NSURLIsRegularFileKey error:nil] || !regular.boolValue) continue;
        NSString* key=url.URLByStandardizingPath.path;
        if (!self.entries[key]) self.entries[key]=@{};
        if (!first) first=key;
    }
    if (!first) { Notice(@"No games found",@"Choose a supported game file or its enclosing folder."); return; }
    self.filters.selectedSegment=0;
    self.search.stringValue=@"";
    self.selected=first;
    [self save];
    [self.grid scrollToItemsAtIndexPaths:self.grid.selectionIndexPaths scrollPosition:NSCollectionViewScrollPositionNearestHorizontalEdge|NSCollectionViewScrollPositionNearestVerticalEdge];
}
- (void)check:(id)sender {
    NSString* path=self.selected;
    if (!path) return;
    NSDictionary* before=Attributes(path);
    uint64_t title=0;
    const char* issue=Cara::MacUI::InspectGame(path.fileSystemRepresentation,title);
    NSDictionary* after=Attributes(path);
    if (issue) { Notice(@"Game file issue",[NSString stringWithUTF8String:issue]); return; }
    if (!before || ![before.fileModificationDate isEqualToDate:after.fileModificationDate] ||
        before.fileSize!=after.fileSize) {
        Notice(@"File changed",@"Check the file again after the copy finishes.");
        return;
    }
    NSMutableDictionary* entry=[self.entries[path] mutableCopy];
    Identify(entry,after,title);
    self.entries[path]=entry;
    [self save];
    Notice(@"File recognized",@"The game headers passed inspection. This check doesn’t test gameplay.");
}
- (void)option:(NSPopUpButton*)sender {
    NSString* path=self.selected;
    if (!path) return;
    NSURL* game=[NSURL fileURLWithPath:path];
    switch (sender.indexOfSelectedItem) {
    case 1: {
        NSMutableDictionary* item=[self.entries[path] mutableCopy];
        item[@"favorite"]=@(![item[@"favorite"] boolValue]);
        self.entries[path]=item;
        break;
    }
    case 2:
    case 3: {
        NSURL* image=nil;
        if (sender.indexOfSelectedItem==2) {
            NSOpenPanel* panel=NSOpenPanel.openPanel;
            panel.allowedContentTypes=@[UTTypePNG,UTTypeJPEG,UTTypeHEIC,UTTypeWebP];
            panel.prompt=@"Choose Cover";
            if (panel.runModal!=NSModalResponseOK) return;
            image=panel.URL;
        }
        NSError* error=nil;
        if (!CaraMacCustomCover(game,image,&error))
            Notice(@"Couldn’t update the cover",error.localizedDescription ?: @"Try another image.");
        [self reload];
        return;
    }
    case 4: [NSWorkspace.sharedWorkspace activateFileViewerSelectingURLs:@[game]]; return;
    case 5: [self.entries removeObjectForKey:path]; break;
    default: return;
    }
    [self save];
}
@end

void Cara::MacUI::BuildLibrary(NSWindow* window, void (^play)(NSURL*)) {
    window.styleMask |= NSWindowStyleMaskResizable;
    window.title=@"Cara";
    window.contentMinSize=NSMakeSize(850,530);
    [window setContentSize:NSMakeSize(1040,660)];
    CaraMacLibrary* browser=[[CaraMacLibrary alloc] initWithFrame:window.contentView.bounds];
    browser.play=play;
    window.contentView=browser;
}
