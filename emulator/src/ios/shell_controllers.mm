// SPDX-License-Identifier: GPL-2.0-or-later
#import "ios/shell_controllers.h"
#import "ios/game_compatibility.h"
#import "ios/game_report.h"
#import <QuartzCore/QuartzCore.h>
#import <AudioToolbox/AudioToolbox.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>
#import "ios/artwork_store.h"
#include <array>
#include <cstring>
#include <cmath>
#include <atomic>

// These short bundled UI sounds use the existing system-sound session policy.
// Never activate or reconfigure the emulator's AudioQueue session here.
static NSDictionary<NSString*,NSNumber*>* CaraMenuSoundIDs;
static void CaraPrepareMenuSounds() {
    static dispatch_once_t once;
    dispatch_once(&once,^{
        [NSUserDefaults.standardUserDefaults registerDefaults:@{@"libraryMenuSounds":@NO,@"libraryTheme":@1}];
        NSMutableDictionary* sounds=[NSMutableDictionary new];
        for(NSString* name in @[@"focus",@"select",@"back",@"favorite",@"confirm",@"cancel",@"launch",@"toggle"]) {
            NSURL* url=[NSBundle.mainBundle URLForResource:name withExtension:@"caf" subdirectory:@"MenuSounds"];
            SystemSoundID identifier=0;
            if(url && AudioServicesCreateSystemSoundID((__bridge CFURLRef)url,&identifier)==kAudioServicesNoError) sounds[name]=@(identifier);
        }
        CaraMenuSoundIDs=sounds;
        if([NSProcessInfo.processInfo.environment[@"CARA_MENU_SOUND_SELF_TEST"] isEqual:@"1"]) {
            if(sounds.count!=8) @throw [NSException exceptionWithName:@"CaraMenuSounds" reason:@"All eight bundled sounds must preload with AudioServices." userInfo:nil];
            NSLog(@"Cara menu sound self-test: all eight bundled CAF sounds preloaded.");
        }
    });
}
static void CaraMenuSound(NSString* name) {
    CaraPrepareMenuSounds();
    if(![NSUserDefaults.standardUserDefaults boolForKey:@"libraryMenuSounds"]) return;
    static CFTimeInterval last=0;
    CFTimeInterval now=CACurrentMediaTime(); if(now-last<.075) return;
    SystemSoundID identifier=CaraMenuSoundIDs[name].unsignedIntValue;
    if(identifier) { last=now; AudioServicesPlaySystemSound(identifier); }
}

static UIColor* CaraOrange() { return [UIColor colorWithRed:1 green:.48 blue:.24 alpha:1]; }
static UIColor* CaraAccent() {
    NSInteger index=[NSUserDefaults.standardUserDefaults integerForKey:@"libraryAccent"];
    return @[[UIColor colorWithRed:0 green:.67 blue:.70 alpha:1],UIColor.systemBlueColor,UIColor.systemPinkColor,UIColor.systemPurpleColor,UIColor.systemGrayColor][MAX(0,MIN(4,index))];
}
static UIColor* CaraBackground() {
    return [UIColor colorWithDynamicProvider:^UIColor*(UITraitCollection* traits) {
        return traits.userInterfaceStyle==UIUserInterfaceStyleDark?[UIColor colorWithRed:.08 green:.09 blue:.10 alpha:1]:[UIColor colorWithRed:.98 green:.97 blue:.97 alpha:1];
    }];
}

// Read only the unencrypted icon section; never initialize or borrow the active
// emulator, decrypt a game, or read the whole ROM just to decorate the library.
static NSDictionary* ReadGameArtwork(CaraLibraryGame* game) {
    BOOL scoped=[game.url startAccessingSecurityScopedResource];
    @try {
        NSNumber* ubiquitous=nil; NSNumber* downloaded=nil;
        [game.url getResourceValue:&ubiquitous forKey:NSURLIsUbiquitousItemKey error:nil];
        [game.url getResourceValue:&downloaded forKey:NSURLUbiquitousItemIsDownloadedKey error:nil];
        if (ubiquitous.boolValue && !downloaded.boolValue) return nil;
        NSFileHandle* file=[NSFileHandle fileHandleForReadingFromURL:game.url error:nil];
        if (!file) return nil;
        NSData* icon=nil;
        @try {
            const auto read=[&](uint64_t offset,NSUInteger count)->NSData* {
                if (offset>game.fileSize || count>game.fileSize-offset) return nil;
                [file seekToFileOffset:offset]; NSData* data=[file readDataOfLength:count];
                return data.length==count?data:nil;
            };
            const auto word=[](const uint8_t* p) { return uint32_t(p[0]) | uint32_t(p[1])<<8 | uint32_t(p[2])<<16 | uint32_t(p[3])<<24; };
            NSData* header=read(0,512);
            if (header.length!=512) return nil;
            const uint8_t* p=(const uint8_t*)header.bytes;
            uint64_t base=0;
            if (!memcmp(p+0x100,"NCSD",4)) { base=uint64_t(word(p+0x120))*512; header=read(base,512); p=(const uint8_t*)header.bytes; }
            if (header.length!=512 || memcmp(p+0x100,"NCCH",4) || !(p[0x18f]&4) || p[0x18e]>8) return nil;
            const uint64_t unit=uint64_t(512)<<p[0x18e];
            const uint64_t exefs=base+uint64_t(word(p+0x1a0))*unit;
            NSData* table=read(exefs,512); if (!table) return nil;
            p=(const uint8_t*)table.bytes;
            for (unsigned n=0;n<10;++n) if (!memcmp(p+16*n,"icon\0\0\0\0",8)) {
                if (word(p+16*n+12)<0x36c0) return nil;
                icon=read(exefs+512+word(p+16*n+8),0x36c0); break;
            }
        } @finally { [file closeFile]; }
        if (icon.length!=0x36c0 || memcmp(icon.bytes,"SMDH",4)) return nil;
        const uint8_t* bytes=(const uint8_t*)icon.bytes;
        NSString* title=nil;
        for (unsigned language : {1u,0u}) {
            const uint8_t* text=bytes+8+language*0x200+0x80;
            NSUInteger count=0; while (count<0x80 && (text[2*count] || text[2*count+1])) ++count;
            NSString* candidate=[[NSString alloc] initWithBytes:text length:count*2 encoding:NSUTF16LittleEndianStringEncoding];
            if (candidate.length) { title=[[candidate stringByReplacingOccurrencesOfString:@"\n" withString:@" "] stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet]; break; }
        }
        std::array<uint8_t,48*48*4> rgba{};
        for (unsigned y=0;y<48;++y) for (unsigned x=0;x<48;++x) {
            unsigned morton=0; for (unsigned bit=0;bit<3;++bit) { morton|=((x>>bit)&1)<<(2*bit); morton|=((y>>bit)&1)<<(2*bit+1); }
            const unsigned index=((y/8)*6+x/8)*64+morton;
            const unsigned value=bytes[0x24c0+index*2] | (unsigned(bytes[0x24c0+index*2+1])<<8);
            auto* out=rgba.data()+(y*48+x)*4;
            out[0]=uint8_t(((value>>11)*255+15)/31); out[1]=uint8_t((((value>>5)&63)*255+31)/63); out[2]=uint8_t(((value&31)*255+15)/31); out[3]=255;
        }
        NSData* pixels=[NSData dataWithBytes:rgba.data() length:rgba.size()];
        CGDataProviderRef provider=CGDataProviderCreateWithCFData((__bridge CFDataRef)pixels);
        CGColorSpaceRef space=CGColorSpaceCreateDeviceRGB();
        CGImageRef cg=CGImageCreate(48,48,8,32,48*4,space,CGBitmapInfo(kCGImageAlphaLast)|kCGBitmapByteOrder32Big,provider,nullptr,false,kCGRenderingIntentDefault);
        UIImage* image=cg?[UIImage imageWithCGImage:cg]:nil;
        if (cg) CGImageRelease(cg); CGColorSpaceRelease(space); CGDataProviderRelease(provider);
        return image?@{@"image":image,@"title":title?:game.title}:nil;
    } @catch (NSException* exception) { return nil; }
    @finally { if (scoped) [game.url stopAccessingSecurityScopedResource]; }
}

// The artwork stays decorative. Text sits on a dark wash even with a white
// custom background, and the entire cover remains visible at any aspect ratio.
static UITableViewCell* CaraGameHeader(NSDictionary* row) {
    UITableViewCell* cell=[[UITableViewCell alloc] initWithStyle:UITableViewCellStyleDefault reuseIdentifier:nil];
    cell.selectionStyle=UITableViewCellSelectionStyleNone;
    cell.backgroundColor=[UIColor colorWithRed:.035 green:.16 blue:.18 alpha:1];
    UIImageView* backdrop=[[UIImageView alloc] initWithImage:row[@"background"]];
    backdrop.contentMode=UIViewContentModeScaleAspectFill;
    backdrop.clipsToBounds=YES;
    backdrop.alpha=.21;
    cell.backgroundView=backdrop;
    UIImageView* cover=[[UIImageView alloc] initWithImage:row[@"cover"] ?: [UIImage systemImageNamed:@"gamecontroller.fill"]];
    cover.tintColor=UIColor.whiteColor;
    cover.contentMode=row[@"cover"] ? UIViewContentModeScaleAspectFit : UIViewContentModeCenter;
    cover.backgroundColor=[UIColor.whiteColor colorWithAlphaComponent:.1];
    cover.layer.cornerRadius=10;
    cover.layer.cornerCurve=kCACornerCurveContinuous;
    cover.clipsToBounds=YES;
    [cover.widthAnchor constraintEqualToConstant:96].active=YES;
    [cover.heightAnchor constraintEqualToAnchor:cover.widthAnchor].active=YES;
    auto label=[](NSString* text, UIFontTextStyle style, CGFloat size, UIFontWeight weight) {
        UILabel* view=[UILabel new];
        view.numberOfLines=0;
        view.text=text;
        view.textColor=UIColor.whiteColor;
        view.font=[[UIFontMetrics metricsForTextStyle:style] scaledFontForFont:[UIFont systemFontOfSize:size weight:weight]];
        view.adjustsFontForContentSizeCategory=YES;
        return view;
    };
    UILabel* platform=label(@"NINTENDO 3DS",UIFontTextStyleCaption2,11,UIFontWeightBold);
    platform.textColor=[UIColor colorWithRed:.52 green:.95 blue:.91 alpha:1];
    UILabel* title=label(row[@"title"],UIFontTextStyleTitle2,22,UIFontWeightBold);
    UILabel* stats=label(row[@"subtitle"],UIFontTextStyleFootnote,13,UIFontWeightMedium);
    stats.textColor=[UIColor.whiteColor colorWithAlphaComponent:.87];
    UIStackView* copy=[[UIStackView alloc] initWithArrangedSubviews:@[platform,title,stats]];
    copy.axis=UILayoutConstraintAxisVertical;
    copy.spacing=5;
    UIStackView* body=[[UIStackView alloc] initWithArrangedSubviews:@[cover,copy]];
    body.translatesAutoresizingMaskIntoConstraints=NO;
    body.spacing=16;
    body.alignment=UIStackViewAlignmentCenter;
    if (UIContentSizeCategoryIsAccessibilityCategory(UITraitCollection.currentTraitCollection.preferredContentSizeCategory)) {
        body.axis=UILayoutConstraintAxisVertical;
        body.alignment=UIStackViewAlignmentLeading;
    }
    UIView* host=cell.contentView;
    [host addSubview:body];
    [NSLayoutConstraint activateConstraints:@[
        [body.leadingAnchor constraintEqualToAnchor:host.leadingAnchor constant:16],
        [body.trailingAnchor constraintEqualToAnchor:host.trailingAnchor constant:-16],
        [body.topAnchor constraintEqualToAnchor:host.topAnchor constant:18],
        [body.bottomAnchor constraintEqualToAnchor:host.bottomAnchor constant:-18]
    ]];
    cell.isAccessibilityElement=YES;
    cell.accessibilityTraits=UIAccessibilityTraitHeader;
    cell.accessibilityLabel=[NSString stringWithFormat:@"%@, Nintendo 3DS, %@",title.text,stats.text];
    return cell;
}

@interface CaraGameCell : UICollectionViewCell
@property(strong,nonatomic) UIImageView* artwork;
@property(strong,nonatomic) UILabel* monogram;
@property(strong,nonatomic) UILabel* titleLabel;
@property(strong,nonatomic) UILabel* subtitle;
@property(copy,nonatomic) NSString* gameKey;
- (void)configure:(CaraLibraryGame*)game;
@end
@implementation CaraGameCell
- (instancetype)initWithFrame:(CGRect)frame {
    if ((self=[super initWithFrame:frame])) {
        UIView* tile=[UIView new]; tile.translatesAutoresizingMaskIntoConstraints=NO;
        tile.backgroundColor=[UIColor colorWithDynamicProvider:^UIColor*(UITraitCollection* t) { return t.userInterfaceStyle==UIUserInterfaceStyleDark?[UIColor colorWithRed:.10 green:.20 blue:.21 alpha:1]:[UIColor colorWithRed:.84 green:.95 blue:.94 alpha:1]; }];
        tile.layer.cornerRadius=22; tile.clipsToBounds=YES;
        _artwork=[UIImageView new]; _artwork.translatesAutoresizingMaskIntoConstraints=NO; _artwork.contentMode=UIViewContentModeScaleAspectFill; _artwork.clipsToBounds=YES;
        _monogram=[UILabel new]; _monogram.translatesAutoresizingMaskIntoConstraints=NO; _monogram.font=[UIFont systemFontOfSize:42 weight:UIFontWeightSemibold]; _monogram.textColor=CaraAccent(); _monogram.textAlignment=NSTextAlignmentCenter;
        [tile addSubview:_artwork]; [tile addSubview:_monogram];
        _titleLabel=[UILabel new]; _titleLabel.numberOfLines=2; _titleLabel.font=[UIFont preferredFontForTextStyle:UIFontTextStyleHeadline]; _titleLabel.adjustsFontForContentSizeCategory=YES;
        _subtitle=[UILabel new]; _subtitle.font=[UIFont preferredFontForTextStyle:UIFontTextStyleCaption1]; _subtitle.adjustsFontForContentSizeCategory=YES; _subtitle.textColor=UIColor.secondaryLabelColor;
        UIStackView* stack=[[UIStackView alloc] initWithArrangedSubviews:@[tile,_titleLabel,_subtitle]]; stack.axis=UILayoutConstraintAxisVertical; stack.spacing=6; stack.translatesAutoresizingMaskIntoConstraints=NO; stack.alignment=UIStackViewAlignmentFill;
        [self.contentView addSubview:stack];
        [NSLayoutConstraint activateConstraints:@[
            [stack.topAnchor constraintEqualToAnchor:self.contentView.topAnchor], [stack.leadingAnchor constraintEqualToAnchor:self.contentView.leadingAnchor], [stack.trailingAnchor constraintEqualToAnchor:self.contentView.trailingAnchor], [stack.bottomAnchor constraintLessThanOrEqualToAnchor:self.contentView.bottomAnchor],
            [tile.heightAnchor constraintEqualToAnchor:tile.widthAnchor],
            [_artwork.topAnchor constraintEqualToAnchor:tile.topAnchor],[_artwork.bottomAnchor constraintEqualToAnchor:tile.bottomAnchor],[_artwork.leadingAnchor constraintEqualToAnchor:tile.leadingAnchor],[_artwork.trailingAnchor constraintEqualToAnchor:tile.trailingAnchor],
            [_monogram.centerXAnchor constraintEqualToAnchor:tile.centerXAnchor],[_monogram.centerYAnchor constraintEqualToAnchor:tile.centerYAnchor],
        ]];
        self.isAccessibilityElement=YES;
        self.accessibilityTraits=UIAccessibilityTraitButton;
    } return self;
}
- (void)configure:(CaraLibraryGame*)game {
    self.gameKey=[NSString stringWithFormat:@"%@-%@-%llu",game.url.absoluteString,game.modified,game.fileSize];
    self.artwork.image=nil; self.monogram.hidden=NO;
    NSArray* words=[game.title componentsSeparatedByCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet];
    NSMutableString* initials=[NSMutableString new];
    for (NSString* word in words) if (word.length && initials.length<2) [initials appendString:[word substringToIndex:1].uppercaseString];
    self.monogram.text=initials.length?initials:@"C";
    self.titleLabel.text=game.title;
    self.subtitle.text=[NSByteCountFormatter stringFromByteCount:game.fileSize countStyle:NSByteCountFormatterCountStyleFile];
    self.accessibilityLabel=[NSString stringWithFormat:@"%@, %@",game.title,self.subtitle.text];
    self.accessibilityHint=@"Opens game details. Long press for library actions.";
}
- (void)setHighlighted:(BOOL)value { [super setHighlighted:value]; self.contentView.alpha=value?.65:1; }
@end

@interface CaraArtworkBrowser : UITableViewController <UISearchBarDelegate>
- (instancetype)initWithStore:(CaraArtworkStore*)store queue:(dispatch_queue_t)queue
                         game:(NSURL*)game title:(NSString*)title hero:(BOOL)hero;
@property(copy,nonatomic) void (^finished)(BOOL changed);
@end

@implementation CaraArtworkBrowser {
    CaraArtworkStore* artwork;
    dispatch_queue_t queue;
    NSURL* game;
    NSString* query;
    BOOL hero;
    NSArray<NSString*>* names;
    NSArray<NSString*>* results;
    NSDictionary<NSString*,NSString*>* searchKeys;
}
- (instancetype)initWithStore:(CaraArtworkStore*)store queue:(dispatch_queue_t)worker
                         game:(NSURL*)url title:(NSString*)title hero:(BOOL)banner {
    if ((self=[super initWithStyle:UITableViewStyleInsetGrouped])) {
        artwork=store; queue=worker; game=url; query=title; hero=banner;
    }
    return self;
}
- (void)viewDidLoad {
    [super viewDidLoad];
    self.title=hero?@"Browse backgrounds":@"Browse covers";
    self.navigationItem.leftBarButtonItem=[[UIBarButtonItem alloc]
        initWithBarButtonSystemItem:UIBarButtonSystemItemCancel target:self action:@selector(cancel)];
    UISearchBar* search=[UISearchBar new];
    search.placeholder=@"Search Nintendo 3DS artwork";
    search.text=query;
    search.delegate=self;
    [search sizeToFit];
    self.tableView.tableHeaderView=search;
    self.tableView.keyboardDismissMode=UIScrollViewKeyboardDismissModeOnDrag;
    [self updateResults];
    __weak CaraArtworkBrowser* owner=self;
    CaraArtworkStore* store=artwork;
    BOOL wantsHero=hero;
    dispatch_async(queue,^{
        NSArray<NSString*>* catalog=[store catalogNamesForHero:wantsHero];
        NSMutableDictionary<NSString*,NSString*>* keys=[NSMutableDictionary dictionaryWithCapacity:catalog.count];
        for (NSString* name in catalog) keys[name]=[CaraArtworkStore normalizedTitle:name];
        dispatch_async(dispatch_get_main_queue(),^{
            CaraArtworkBrowser* browser=owner;
            if (!browser) return;
            browser->names=catalog;
            browser->searchKeys=keys;
            [browser updateResults];
        });
    });
}
- (void)updateResults {
    NSString* term=[query stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet];
    NSString* normalized=[CaraArtworkStore normalizedTitle:term?:@""];
    results=term.length?[names filteredArrayUsingPredicate:[NSPredicate predicateWithBlock:^BOOL(NSString* name, NSDictionary* bindings) {
        return [name.stringByDeletingPathExtension localizedStandardContainsString:term] ||
            (normalized.length && [self->searchKeys[name] containsString:normalized]);
    }]]:names;
    UILabel* status=[UILabel new];
    status.textAlignment=NSTextAlignmentCenter;
    status.textColor=UIColor.secondaryLabelColor;
    status.numberOfLines=0;
    status.text=!names?@"Loading artwork…":!names.count?@"Artwork is unavailable. Check your connection and try again.":
        @"No matches. Try a shorter title or clear the search to browse.";
    self.tableView.backgroundView=results.count?nil:status;
    [self.tableView reloadData];
}
- (void)searchBar:(UISearchBar*)bar textDidChange:(NSString*)text { query=[text copy]; [self updateResults]; }
- (void)searchBarSearchButtonClicked:(UISearchBar*)bar { [bar resignFirstResponder]; }
- (NSInteger)tableView:(UITableView*)table numberOfRowsInSection:(NSInteger)section { return results.count; }
- (UITableViewCell*)tableView:(UITableView*)table cellForRowAtIndexPath:(NSIndexPath*)path {
    UITableViewCell* cell=[table dequeueReusableCellWithIdentifier:@"catalog"]?:
        [[UITableViewCell alloc] initWithStyle:UITableViewCellStyleDefault reuseIdentifier:@"catalog"];
    cell.textLabel.text=results[path.row].stringByDeletingPathExtension;
    cell.textLabel.numberOfLines=0;
    cell.accessoryType=UITableViewCellAccessoryDisclosureIndicator;
    return cell;
}
- (void)tableView:(UITableView*)table didSelectRowAtIndexPath:(NSIndexPath*)path {
    [table deselectRowAtIndexPath:path animated:YES];
    [self.view endEditing:YES];
    NSString* name=results[path.row];
    UIViewController* preview=[UIViewController new];
    preview.title=@"Preview";
    preview.view.backgroundColor=CaraBackground();
    UILabel* title=[UILabel new];
    title.text=name.stringByDeletingPathExtension;
    title.font=[UIFont preferredFontForTextStyle:UIFontTextStyleHeadline];
    title.adjustsFontForContentSizeCategory=YES;
    title.numberOfLines=0;
    UIImageView* image=[UIImageView new];
    image.contentMode=UIViewContentModeScaleAspectFit;
    image.accessibilityLabel=title.text;
    image.isAccessibilityElement=YES;
    UILabel* status=[UILabel new];
    status.text=@"Loading preview…";
    status.textColor=UIColor.secondaryLabelColor;
    status.numberOfLines=0;
    [title setContentCompressionResistancePriority:UILayoutPriorityRequired forAxis:UILayoutConstraintAxisVertical];
    [status setContentCompressionResistancePriority:UILayoutPriorityRequired forAxis:UILayoutConstraintAxisVertical];
    [image setContentCompressionResistancePriority:UILayoutPriorityDefaultLow forAxis:UILayoutConstraintAxisVertical];
    [image setContentCompressionResistancePriority:UILayoutPriorityDefaultLow forAxis:UILayoutConstraintAxisHorizontal];
    UIStackView* stack=[[UIStackView alloc] initWithArrangedSubviews:@[title,image,status]];
    stack.axis=UILayoutConstraintAxisVertical;
    stack.spacing=16;
    stack.translatesAutoresizingMaskIntoConstraints=NO;
    [preview.view addSubview:stack];
    UILayoutGuide* guide=preview.view.safeAreaLayoutGuide;
    [NSLayoutConstraint activateConstraints:@[[stack.leadingAnchor constraintEqualToAnchor:guide.leadingAnchor constant:24],
        [stack.trailingAnchor constraintEqualToAnchor:guide.trailingAnchor constant:-24],
        [stack.topAnchor constraintEqualToAnchor:guide.topAnchor constant:20],
        [stack.bottomAnchor constraintEqualToAnchor:guide.bottomAnchor constant:-20]]];
    __weak CaraArtworkBrowser* owner=self;
    __weak UIViewController* shown=preview;
    UIBarButtonItem* use=[[UIBarButtonItem alloc]
        initWithPrimaryAction:[UIAction actionWithTitle:@"Use artwork" image:nil identifier:nil handler:^(UIAction* action) {
            [owner saveImage:image.image preview:shown];
        }]];
    use.enabled=NO;
    preview.navigationItem.rightBarButtonItem=use;
    [self.navigationController pushViewController:preview animated:YES];
    CaraArtworkStore* store=artwork;
    BOOL wantsHero=hero;
    dispatch_async(queue,^{
        UIImage* loaded=[store catalogImageNamed:name hero:wantsHero];
        dispatch_async(dispatch_get_main_queue(),^{
            if (!shown) return;
            image.image=loaded;
            use.enabled=loaded!=nil;
            status.hidden=loaded!=nil;
            status.text=@"This preview couldn’t be loaded. Go back and try again.";
        });
    });
}
- (void)saveImage:(UIImage*)image preview:(UIViewController*)preview {
    if (!image || !preview) return;
    preview.navigationItem.rightBarButtonItem.enabled=NO;
    preview.navigationItem.hidesBackButton=YES;
    dispatch_async(queue,^{
        NSError* failure=nil;
        BOOL saved=[self->artwork saveArtworkImage:image forGame:self->game hero:self->hero error:&failure];
        dispatch_async(dispatch_get_main_queue(),^{
            if (saved) { [self close:YES]; return; }
            preview.navigationItem.hidesBackButton=NO;
            preview.navigationItem.rightBarButtonItem.enabled=YES;
            UIAlertController* alert=[UIAlertController alertControllerWithTitle:@"Couldn’t save artwork"
                message:failure.localizedDescription preferredStyle:UIAlertControllerStyleAlert];
            [alert addAction:[UIAlertAction cara_actionWithTitle:@"OK" style:UIAlertActionStyleDefault handler:nil]];
            [self.navigationController.topViewController presentViewController:alert animated:YES completion:nil];
        });
    });
}
- (void)cancel { [self close:NO]; }
- (void)close:(BOOL)changed { [self dismissViewControllerAnimated:YES completion:^{ if (self.finished) self.finished(changed); }]; }
@end

static NSString* ArtworkCacheKey(CaraLibraryGame* game) {
    return [NSString stringWithFormat:@"%@-%@-%llu",game.url,game.modified,game.fileSize];
}

static NSString* CaraPlayDuration(NSTimeInterval seconds) {
    if (!(seconds>0)) return @"";
    NSInteger minutes=(NSInteger)seconds/60;
    if (!minutes) return [NSString stringWithFormat:@"%lds",long(MAX(1,(NSInteger)seconds))];
    if (minutes<60) return [NSString stringWithFormat:@"%ldm",long(minutes)];
    return [NSString stringWithFormat:@"%ldh %ldm",long(minutes/60),long(minutes%60)];
}

@interface CaraLibraryController () <UICollectionViewDataSource,UICollectionViewDelegate,UISearchResultsUpdating,UIDocumentPickerDelegate>
@end
@implementation CaraLibraryController {
    UICollectionView* collection;
    NSArray<CaraLibraryGame*>* games;
    NSArray<CaraLibraryGame*>* filtered;
    UISegmentedControl* tabs;
    UISearchController* search;
    UILabel* countLabel;
    UILabel* heroTitle;
    UILabel* heroSubtitle;
    UIImageView* heroArtwork;
    UIImageView* heroBackground;
    UIView* hero;
    UIButton* heroPlay;
    UILabel* eyebrow;
    UIButton* filterButton;
    NSString* collectionName;
    NSMutableSet<NSURL*>* resumeURLs;
    NSDictionary* checkpoint;
    unsigned checkpointGeneration;
    BOOL checking;
    BOOL librarySuspended;
    NSCache* artworkCache;
    CaraArtworkStore* artworkStore;
    CaraLibraryGame* artworkImportGame;
    BOOL artworkImportHero;
    dispatch_queue_t artworkQueue;
    dispatch_queue_t artworkDiskQueue;
    NSMutableDictionary<NSString*,NSMutableArray*>* pendingArtwork;
    std::atomic<unsigned> artworkGeneration;
    CaraLibraryGame* recent;
    BOOL scanning;
    BOOL reloadPending;
    BOOL sortRecent;
    UILabel* syncLabel;
    UILabel* playSummary;
    UIStackView* libraryBody;
    UIButton* footerAdd;
}
- (void)viewDidLoad {
    [super viewDidLoad]; CaraPrepareMenuSounds(); self.view.backgroundColor=CaraBackground(); self.view.tintColor=CaraAccent();
    self.navigationController.navigationBar.prefersLargeTitles=NO;
    tabs=[[UISegmentedControl alloc] initWithItems:@[@"Collection",@"Favorites",@"Recently played"]]; tabs.selectedSegmentIndex=0; tabs.selectedSegmentTintColor=CaraAccent();
    [tabs addTarget:self action:@selector(tabChanged) forControlEvents:UIControlEventValueChanged]; self.navigationItem.titleView=tabs;
    UIBarButtonItem* settings=[[UIBarButtonItem alloc] initWithImage:[UIImage systemImageNamed:@"gearshape"] style:UIBarButtonItemStylePlain target:self action:@selector(settingsTapped)]; settings.accessibilityLabel=@"Settings";
    self.navigationItem.leftBarButtonItem=settings;
    search=[[UISearchController alloc] initWithSearchResultsController:nil]; search.searchResultsUpdater=self; search.obscuresBackgroundDuringPresentation=NO; search.searchBar.placeholder=@"Search your collection"; self.navigationItem.searchController=search; self.navigationItem.hidesSearchBarWhenScrolling=NO; self.definesPresentationContext=YES;
    artworkCache=[NSCache new]; artworkCache.totalCostLimit=32*1024*1024; artworkCache.countLimit=80;
    NSURL* artworkRoot=[[NSFileManager.defaultManager URLsForDirectory:NSApplicationSupportDirectory inDomains:NSUserDomainMask].firstObject URLByAppendingPathComponent:@"CaraArtwork"];
    artworkStore=[[CaraArtworkStore alloc] initWithRoot:artworkRoot];
    pendingArtwork=[NSMutableDictionary new];
    artworkDiskQueue=dispatch_queue_create("com.dmikey.cara.library.local-art",DISPATCH_QUEUE_SERIAL);
    artworkQueue=dispatch_queue_create("com.dmikey.cara.library.artwork",DISPATCH_QUEUE_SERIAL);
    hero=[UIView new]; hero.backgroundColor=UIColor.secondarySystemGroupedBackgroundColor; hero.layer.cornerRadius=24; hero.clipsToBounds=YES;
    // Fade the per-game banner into the system surface under the text. The
    // foreground remains the actual save thumbnail, or the cover when absent.
    heroBackground=[[UIImageView alloc] initWithFrame:hero.bounds];
    heroBackground.autoresizingMask=UIViewAutoresizingFlexibleWidth|UIViewAutoresizingFlexibleHeight;
    heroBackground.contentMode=UIViewContentModeScaleAspectFill;
    heroBackground.clipsToBounds=YES;
    heroBackground.isAccessibilityElement=NO;
    CAGradientLayer* fade=[CAGradientLayer layer];
    fade.startPoint=CGPointMake(0,.5); fade.endPoint=CGPointMake(1,.5);
    fade.colors=@[(id)UIColor.clearColor.CGColor,(id)[UIColor.blackColor colorWithAlphaComponent:.08].CGColor,
                  (id)[UIColor.blackColor colorWithAlphaComponent:.58].CGColor];
    fade.locations=@[@0,@.55,@1];
    heroBackground.layer.mask=fade;
    [hero addSubview:heroBackground];
    heroArtwork=[UIImageView new]; heroArtwork.contentMode=UIViewContentModeScaleAspectFit; heroArtwork.layer.cornerRadius=20; heroArtwork.clipsToBounds=YES; heroArtwork.tintColor=CaraAccent();
    eyebrow=[UILabel new]; eyebrow.text=@"CONTINUE PLAYING"; eyebrow.adjustsFontSizeToFitWidth=YES; eyebrow.font=[UIFont systemFontOfSize:12 weight:UIFontWeightBold]; eyebrow.textColor=CaraAccent();
    heroTitle=[UILabel new]; heroTitle.font=[UIFont systemFontOfSize:24 weight:UIFontWeightBold]; heroTitle.adjustsFontSizeToFitWidth=YES; heroTitle.minimumScaleFactor=.65; heroTitle.numberOfLines=2;
    heroSubtitle=[UILabel new]; heroSubtitle.font=[UIFont preferredFontForTextStyle:UIFontTextStyleSubheadline]; heroSubtitle.textColor=UIColor.secondaryLabelColor; heroSubtitle.numberOfLines=2;
    heroPlay=[UIButton buttonWithType:UIButtonTypeSystem]; UIButtonConfiguration* play=[UIButtonConfiguration filledButtonConfiguration];
    play.image=[UIImage systemImageNamed:@"play.fill"]; play.imagePadding=6; play.cornerStyle=UIButtonConfigurationCornerStyleCapsule;
    heroPlay.configuration=play; [heroPlay addTarget:self action:@selector(openRecent) forControlEvents:UIControlEventTouchUpInside]; heroPlay.layer.cornerRadius=20;
    UIStackView* copy=[[UIStackView alloc] initWithArrangedSubviews:@[eyebrow,heroTitle,heroSubtitle,heroPlay]]; copy.axis=UILayoutConstraintAxisVertical; copy.spacing=10;
    UIStackView* heroBody=[[UIStackView alloc] initWithArrangedSubviews:@[copy,heroArtwork]]; heroBody.spacing=12; heroBody.alignment=UIStackViewAlignmentCenter; heroBody.translatesAutoresizingMaskIntoConstraints=NO; [hero addSubview:heroBody];
    NSLayoutConstraint* heroArtworkWidth=[heroArtwork.widthAnchor constraintEqualToAnchor:heroBody.widthAnchor multiplier:.40];
    heroArtworkWidth.priority=999;
    NSLayoutConstraint* heroBottom=[heroBody.bottomAnchor constraintEqualToAnchor:hero.bottomAnchor constant:-20];
    heroBottom.priority=999;
    [heroArtwork setContentCompressionResistancePriority:UILayoutPriorityDefaultLow forAxis:UILayoutConstraintAxisHorizontal];
    heroArtwork.backgroundColor=[CaraAccent() colorWithAlphaComponent:.08];
    hero.layer.cornerCurve=kCACornerCurveContinuous;
    heroArtwork.layer.cornerCurve=kCACornerCurveContinuous;
    [NSLayoutConstraint activateConstraints:@[[heroBody.leadingAnchor constraintEqualToAnchor:hero.leadingAnchor constant:24],[heroBody.trailingAnchor constraintEqualToAnchor:hero.trailingAnchor constant:-24],[heroBody.topAnchor constraintEqualToAnchor:hero.topAnchor constant:20],heroBottom,heroArtworkWidth,[heroArtwork.heightAnchor constraintEqualToConstant:145]]];
    countLabel=[UILabel new]; countLabel.font=[UIFont systemFontOfSize:23 weight:UIFontWeightBold]; countLabel.text=@"Your collection";
    UIButton* sort=[UIButton buttonWithType:UIButtonTypeSystem]; sort.configuration=[UIButtonConfiguration borderedButtonConfiguration]; [sort setTitle:@"Sort" forState:UIControlStateNormal]; sort.showsMenuAsPrimaryAction=YES;
    __weak CaraLibraryController* owner=self;
    sort.menu=[UIMenu menuWithChildren:@[[UIAction actionWithTitle:@"Title" image:[UIImage systemImageNamed:@"textformat.abc"] identifier:nil handler:^(UIAction* a) { CaraLibraryController* c=owner; if(c) { c->sortRecent=NO; CaraMenuSound(@"select"); [c filterGames]; } }],[UIAction actionWithTitle:@"Recently played" image:[UIImage systemImageNamed:@"clock"] identifier:nil handler:^(UIAction* a) { CaraLibraryController* c=owner; if(c) { c->sortRecent=YES; CaraMenuSound(@"select"); [c filterGames]; } }]]];
    filterButton=[UIButton buttonWithType:UIButtonTypeSystem];
    [filterButton setImage:[UIImage systemImageNamed:@"line.3.horizontal.decrease.circle"] forState:UIControlStateNormal];
    [filterButton.widthAnchor constraintEqualToConstant:44].active=YES;
    filterButton.accessibilityLabel=@"Smart collections";
    [filterButton addTarget:self action:@selector(chooseCollection) forControlEvents:UIControlEventTouchUpInside];
    countLabel.adjustsFontSizeToFitWidth=YES; countLabel.minimumScaleFactor=.57;
    UIStackView* heading=[[UIStackView alloc] initWithArrangedSubviews:@[countLabel,[UIView new],filterButton,sort]]; heading.alignment=UIStackViewAlignmentCenter;
    UICollectionViewFlowLayout* layout=[UICollectionViewFlowLayout new]; layout.minimumInteritemSpacing=18; layout.minimumLineSpacing=22;
    collection=[[UICollectionView alloc] initWithFrame:CGRectZero collectionViewLayout:layout]; collection.backgroundColor=UIColor.clearColor; collection.alwaysBounceVertical=YES; collection.delegate=self; collection.dataSource=self; [collection registerClass:CaraGameCell.class forCellWithReuseIdentifier:@"game"];
    UIRefreshControl* refresh=[UIRefreshControl new]; [refresh addTarget:self action:@selector(reloadLibrary) forControlEvents:UIControlEventValueChanged]; collection.refreshControl=refresh;
    footerAdd=[UIButton buttonWithType:UIButtonTypeSystem]; footerAdd.configuration=[UIButtonConfiguration borderedButtonConfiguration]; [footerAdd setTitle:@"＋  Add games" forState:UIControlStateNormal]; [footerAdd addTarget:self action:@selector(addTapped) forControlEvents:UIControlEventTouchUpInside];
    syncLabel=[UILabel new]; syncLabel.font=[UIFont preferredFontForTextStyle:UIFontTextStyleCaption1]; syncLabel.textColor=UIColor.secondaryLabelColor; syncLabel.numberOfLines=2;
    playSummary=[UILabel new];
    playSummary.font=[UIFont preferredFontForTextStyle:UIFontTextStyleFootnote];
    playSummary.textColor=CaraAccent();
    playSummary.adjustsFontSizeToFitWidth=YES;
    playSummary.hidden=YES;
    UIStackView* footerText=[[UIStackView alloc] initWithArrangedSubviews:@[playSummary,syncLabel]];
    footerText.axis=UILayoutConstraintAxisVertical;
    footerText.spacing=2;
    UIStackView* footer=[[UIStackView alloc] initWithArrangedSubviews:@[footerAdd,footerText]]; footer.spacing=20; footer.alignment=UIStackViewAlignmentCenter;
    UIStackView* body=[[UIStackView alloc] initWithArrangedSubviews:@[hero,heading,collection,footer]]; libraryBody=body; body.axis=UILayoutConstraintAxisVertical; body.spacing=18; body.translatesAutoresizingMaskIntoConstraints=NO; [self.view addSubview:body];
    [NSLayoutConstraint activateConstraints:@[[body.leadingAnchor constraintEqualToAnchor:self.view.safeAreaLayoutGuide.leadingAnchor constant:24],[body.trailingAnchor constraintEqualToAnchor:self.view.safeAreaLayoutGuide.trailingAnchor constant:-24],[body.topAnchor constraintEqualToAnchor:self.view.safeAreaLayoutGuide.topAnchor constant:12],[body.bottomAnchor constraintEqualToAnchor:self.view.safeAreaLayoutGuide.bottomAnchor constant:-12]]];
    [self reloadLibrary];
}
- (void)viewWillAppear:(BOOL)animated { [super viewWillAppear:animated]; [self applyAppearance]; }
- (void)applyAppearance { NSInteger style=[NSUserDefaults.standardUserDefaults integerForKey:@"libraryTheme"]; self.navigationController.overrideUserInterfaceStyle=style==1?UIUserInterfaceStyleLight:style==2?UIUserInterfaceStyleDark:UIUserInterfaceStyleUnspecified; self.view.tintColor=CaraAccent(); self.navigationController.navigationBar.tintColor=CaraAccent(); tabs.selectedSegmentTintColor=CaraAccent(); [collection reloadData]; }
- (void)viewDidLayoutSubviews {
    [super viewDidLayoutSubviews]; CGFloat width=collection.bounds.size.width; NSInteger columns=MAX(2,MIN(6,NSInteger(width/158))); CGFloat side=floor((width-(columns-1)*18)/columns);
    UICollectionViewFlowLayout* layout=(id)collection.collectionViewLayout; CGSize size=CGSizeMake(side,side+64); if(!CGSizeEqualToSize(layout.itemSize,size)) layout.itemSize=size;
    hero.hidden=!recent || self.view.safeAreaLayoutGuide.layoutFrame.size.height<510 || tabs.selectedSegmentIndex!=0 || collectionName.length || search.searchBar.text.length;
    heroArtwork.hidden=self.view.bounds.size.width<335;
    heroBackground.hidden=heroArtwork.hidden || UIAccessibilityIsReduceTransparencyEnabled();
    [CATransaction begin];
    [CATransaction setDisableActions:YES];
    heroBackground.frame=hero.bounds;
    heroBackground.layer.mask.frame=heroBackground.bounds;
    [CATransaction commit];
    heroTitle.numberOfLines=self.view.safeAreaLayoutGuide.layoutFrame.size.height<620?1:2;
    libraryBody.spacing=self.view.bounds.size.height<800?9:18;
    tabs.apportionsSegmentWidthsByContent=YES;
    BOOL narrow=self.view.bounds.size.width<700;
    if(narrow && tabs.superview!=libraryBody) { self.navigationItem.titleView=nil; [libraryBody insertArrangedSubview:tabs atIndex:0]; }
    else if(!narrow && tabs.superview==libraryBody) { [libraryBody removeArrangedSubview:tabs]; [tabs removeFromSuperview]; self.navigationItem.titleView=tabs; }
    if(!narrow) tabs.frame=CGRectMake(0,0,MIN(560,self.view.bounds.size.width-200),34);
}
- (void)reloadLibrary {
    librarySuspended=NO;
    [self applyAppearance];
    if (scanning) { reloadPending=YES; return; }
    scanning=YES;
    [self.store scan:^(NSArray* result,NSString* error) {
        self->scanning=NO;
        if (self->librarySuspended) return;
        self->games=result;
        [self->collection.refreshControl endRefreshing];
        [self refreshCheckpoints];
        if (error) self->syncLabel.text=error;
        if (self->reloadPending) { self->reloadPending=NO; [self reloadLibrary]; }
    }];
}
- (void)refreshCheckpoints {
    unsigned token=++checkpointGeneration;
    checkpoint=nil;
    recent=nil;
    resumeURLs=[NSMutableSet new];
    NSMutableArray* candidates=[NSMutableArray new];
    NSDate* last=NSDate.distantPast;
    for (CaraLibraryGame* game in games) {
        NSDictionary* data=[self.store metadataForGame:game.url];
        if (data[@"lastPlayed"] && [data[@"lastPlayed"] compare:last]==NSOrderedDescending) {
            recent=game; last=data[@"lastPlayed"];
        }
        if (self.statesForGame && data[@"stateID"] && data[@"gameHash"]) [candidates addObject:game];
    }
    if (self.canResume) for (CaraLibraryGame* game in games) {
        if ([game.url.URLByStandardizingPath isEqual:self.activeGameURL.URLByStandardizingPath]) {
            recent=game;
            [resumeURLs addObject:game.url];
            break;
        }
    }
    checking=candidates.count>0;
    [self filterGames];
    if (checking) [self inspectCheckpoints:candidates index:0 generation:token];
}
- (BOOL)liveRecent {
    return self.canResume && [recent.url.URLByStandardizingPath isEqual:self.activeGameURL.URLByStandardizingPath];
}
- (void)inspectCheckpoints:(NSArray<CaraLibraryGame*>*)list index:(NSUInteger)i generation:(unsigned)token {
    // The session catalog reads live settings. Yield between titles and discard stale scans.
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW,12*NSEC_PER_MSEC),dispatch_get_main_queue(),^{
        if (self->checkpointGeneration!=token) return;
        CaraLibraryGame* game=list[i];
        NSDictionary* item=self.statesForGame?CaraNewestCheckpoint(self.statesForGame(game.url)):nil;
        if (item) {
            [self->resumeURLs addObject:game.url];
            NSComparisonResult order=[item[@"date"] compare:self->checkpoint[@"date"]?:NSDate.distantPast];
            if (![self liveRecent] && (order==NSOrderedDescending ||
                (order==NSOrderedSame && [game.url.path compare:self->recent.url.path]==NSOrderedAscending))) {
                self->recent=game;
                self->checkpoint=item;
            }
        }
        if (i+1<list.count) [self inspectCheckpoints:list index:i+1 generation:token];
        else { self->checking=NO; [self filterGames]; }
    });
}
- (void)updateContinueCard {
    heroBackground.image=nil;
    if (!recent) { heroArtwork.image=nil; return; }
    BOOL live=[self liveRecent];
    NSDictionary* info=[self.store metadataForGame:recent.url];
    BOOL pending=checking && !live;
    heroTitle.text=[self displayTitleForGame:recent];
    eyebrow.text=live || checkpoint ? @"CONTINUE PLAYING" : @"LAST PLAYED";
    NSDate* date=checkpoint[@"date"]?:info[@"lastPlayed"];
    NSString* when=date?[[NSRelativeDateTimeFormatter new] localizedStringForDate:date relativeToDate:NSDate.date]:nil;
    NSString* source=live?@"Paused":pending?@"Checking saves…":checkpoint?@"Saved":@"Played";
    NSString* elapsed=CaraPlayDuration([info[@"playSeconds"] doubleValue]);
    heroSubtitle.text=[NSString stringWithFormat:@"%@%@%@",source,
        when && !live && !pending?[@" " stringByAppendingString:when]:@"",
        elapsed.length?[@"  ·  " stringByAppendingString:elapsed]:@""];
    heroPlay.enabled=!pending;
    [heroPlay setTitle:live || checkpoint?@"Resume":@"Start game" forState:UIControlStateNormal];
    heroArtwork.image=live?nil:checkpoint[@"preview"];
    heroArtwork.contentMode=UIViewContentModeScaleAspectFit;
    if (pending || tabs.selectedSegmentIndex!=0 || collectionName.length || search.searchBar.text.length) return;
    CaraLibraryGame* target=recent;
    unsigned token=checkpointGeneration;
    [self artwork:target completion:^(NSDictionary* m) {
        if (self->recent!=target || self->checkpointGeneration!=token) return;
        self->heroBackground.image=m[@"hero"];
        if (![self liveRecent] && self->checkpoint[@"preview"]) return;
        self->heroArtwork.image=m[@"image"]?:[UIImage systemImageNamed:@"gamecontroller"];
        self->heroTitle.text=[self displayTitleForGame:target];
    }];
}
- (void)chooseCollection {
    UIAlertController* menu=[UIAlertController alertControllerWithTitle:@"Smart collections" message:nil preferredStyle:UIAlertControllerStyleActionSheet];
    NSMutableOrderedSet* collections=[NSMutableOrderedSet new];
    NSMutableOrderedSet* genres=[NSMutableOrderedSet new];
    for (CaraLibraryGame* game in games) {
        NSDictionary* entry=[self.store metadataForGame:game.url];
        for (NSString* label in entry[@"collections"])
            [collections addObject:[@"Folder · " stringByAppendingString:label]];
        NSString* genre=entry[@"genre"];
        if (genre.length) [genres addObject:genre];
    }
    NSArray* names=[@[@"All games",@"Ready to resume",@"Most played",@"Played this week",@"Never played",@"Custom settings",@"Unfiled",@"No genre"] arrayByAddingObjectsFromArray:[genres.array sortedArrayUsingSelector:@selector(localizedStandardCompare:)]];
    names=[names arrayByAddingObjectsFromArray:[collections.array sortedArrayUsingSelector:@selector(localizedStandardCompare:)]];
    for (NSString* name in names) {
        [menu addAction:[UIAlertAction cara_actionWithTitle:name style:UIAlertActionStyleDefault handler:^(UIAlertAction* item) {
            self->collectionName=[name isEqual:@"All games"]?nil:name;
            [self filterGames];
        }]];
    }
    [menu addAction:[UIAlertAction cara_actionWithTitle:@"Cancel" style:UIAlertActionStyleCancel handler:nil]];
    menu.popoverPresentationController.sourceView=filterButton;
    menu.popoverPresentationController.sourceRect=filterButton.bounds;
    [self presentViewController:menu animated:YES completion:nil];
}
- (void)editCollections:(CaraLibraryGame*)game {
    UIAlertController* dialog=[UIAlertController alertControllerWithTitle:@"Collections"
        message:@"Separate names with commas. Leave blank to remove this game from all collections."
        preferredStyle:UIAlertControllerStyleAlert];
    [dialog addTextFieldWithConfigurationHandler:^(UITextField* field) {
        field.placeholder=@"Road trips, Family";
        field.text=[[self.store metadataForGame:game.url][@"collections"] componentsJoinedByString:@", "];
    }];
    __weak UIAlertController* weakDialog=dialog;
    [dialog addAction:[UIAlertAction cara_actionWithTitle:@"Cancel" style:UIAlertActionStyleCancel handler:nil]];
    [dialog addAction:[UIAlertAction cara_actionWithTitle:@"Save" style:UIAlertActionStyleDefault handler:^(UIAlertAction* action) {
        NSMutableOrderedSet* labels=[NSMutableOrderedSet new];
        for (NSString* part in [weakDialog.textFields.firstObject.text componentsSeparatedByString:@","]) {
            NSString* label=[part stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet];
            if (label.length) [labels addObject:label];
        }
        [self.store setMetadata:@{@"collections":labels.array} forGame:game.url];
        [self filterGames];
    }]];
    [self presentViewController:dialog animated:YES completion:nil];
}
- (void)chooseGenre:(CaraLibraryGame*)game {
    UIAlertController* menu=[UIAlertController alertControllerWithTitle:@"Genre" message:[self displayTitleForGame:game] preferredStyle:UIAlertControllerStyleActionSheet];
    for (NSString* genre in @[@"Action",@"Adventure",@"Fighting",@"Platformer",@"Puzzle",@"Racing",@"Rhythm",@"Role-playing",@"Simulation",@"Sports",@"Strategy",@"Other",@"No genre"]) {
        [menu addAction:[UIAlertAction cara_actionWithTitle:genre style:UIAlertActionStyleDefault handler:^(UIAlertAction* item) {
            [self.store setMetadata:@{@"genre":[genre isEqual:@"No genre"]?@"":genre} forGame:game.url];
            [self filterGames];
        }]];
    }
    [menu addAction:[UIAlertAction cara_actionWithTitle:@"Cancel" style:UIAlertActionStyleCancel handler:nil]];
    menu.popoverPresentationController.sourceView=self.view;
    menu.popoverPresentationController.sourceRect=CGRectMake(CGRectGetMidX(self.view.bounds),CGRectGetMidY(self.view.bounds),1,1);
    [self presentViewController:menu animated:YES completion:nil];
}
- (void)tabChanged { CaraMenuSound(@"focus"); [self filterGames]; }
- (NSString*)reportTitleForURL:(NSURL*)url {
    NSString* override=[self.store displayTitleOverrideForGame:url];
    if (override.length) return override;
    // The ordinary library label may fall back to a private file name.
    for (CaraLibraryGame* item in games) {
        if (![item.url isEqual:url]) continue;
        NSString* title=[artworkCache objectForKey:ArtworkCacheKey(item)][@"title"];
        return [title isEqual:item.title] ? nil : title;
    }
    return nil;
}
- (NSString*)displayTitleForGame:(CaraLibraryGame*)game {
    return [self.store displayTitleOverrideForGame:game.url] ?: [artworkCache objectForKey:ArtworkCacheKey(game)][@"title"] ?: game.title;
}
- (UIView*)phoneLibraryWelcome {
    UIView* background=[UIView new];
    UILabel* prompt=[UILabel new];
    prompt.text=@"Choose a Nintendo 3DS game from Files.";
    prompt.textColor=UIColor.secondaryLabelColor;
    prompt.font=[UIFont preferredFontForTextStyle:UIFontTextStyleBody];
    prompt.adjustsFontForContentSizeCategory=YES;
    prompt.textAlignment=NSTextAlignmentCenter;
    prompt.numberOfLines=0;
    UIButton* button=[UIButton buttonWithType:UIButtonTypeSystem];
    UIButtonConfiguration* configuration=[UIButtonConfiguration filledButtonConfiguration];
    configuration.title=@"Add games";
    configuration.image=[UIImage systemImageNamed:@"plus"];
    configuration.imagePadding=8;
    configuration.contentInsets=NSDirectionalEdgeInsetsMake(10,20,10,20);
    button.configuration=configuration;
    [button addTarget:self action:@selector(addTapped) forControlEvents:UIControlEventTouchUpInside];
    UIStackView* body=[[UIStackView alloc] initWithArrangedSubviews:@[prompt,button]];
    body.axis=UILayoutConstraintAxisVertical;
    body.alignment=UIStackViewAlignmentCenter;
    body.spacing=14;
    body.translatesAutoresizingMaskIntoConstraints=NO;
    [background addSubview:body];
    [NSLayoutConstraint activateConstraints:@[
        [body.centerXAnchor constraintEqualToAnchor:background.centerXAnchor],
        [body.centerYAnchor constraintEqualToAnchor:background.centerYAnchor],
        [body.widthAnchor constraintEqualToAnchor:background.widthAnchor constant:-24],
        [button.heightAnchor constraintGreaterThanOrEqualToConstant:44],
    ]];
    return background;
}
- (void)filterGames {
    NSString* query=search.searchBar.text?:@"";
    NSInteger tab=tabs.selectedSegmentIndex;
    BOOL most=[collectionName isEqual:@"Most played"];
    NSDate* today=NSDate.date;
    NSMutableDictionary<NSURL*,NSDictionary*>* info=[NSMutableDictionary new];
    NSTimeInterval total=0;
    for (CaraLibraryGame* game in games) {
        NSDictionary* item=[self.store metadataForGame:game.url];
        info[game.url]=item;
        total+=[item[@"playSeconds"] doubleValue];
    }
    filtered=[games filteredArrayUsingPredicate:[NSPredicate predicateWithBlock:^BOOL(CaraLibraryGame* game,NSDictionary* b) {
        NSDictionary* item=info[game.url];
        if (tab==1 && ![item[@"favorite"] boolValue]) return NO;
        if (tab==2 && !item[@"lastPlayed"]) return NO;
        if (query.length && ![[self displayTitleForGame:game] localizedStandardContainsString:query] &&
            ![game.title localizedStandardContainsString:query] && ![item[@"genre"] localizedStandardContainsString:query]) return NO;
        NSString* name=self->collectionName;
        if (!name) return YES;
        if (most) return [item[@"playSeconds"] doubleValue]>0;
        if ([name isEqual:@"Never played"]) return !item[@"lastPlayed"] && ![item[@"playSeconds"] doubleValue];
        if ([name isEqual:@"Ready to resume"]) return [self->resumeURLs containsObject:game.url];
        if ([name isEqual:@"Played this week"]) return [item[@"lastPlayed"] isKindOfClass:NSDate.class] &&
            [NSCalendar.currentCalendar isDate:item[@"lastPlayed"] equalToDate:today toUnitGranularity:NSCalendarUnitWeekOfYear];
        if ([name isEqual:@"Custom settings"]) return [item[@"overrides"] count]>0;
        if ([name isEqual:@"Unfiled"]) return ![item[@"collections"] count];
        if ([name isEqual:@"No genre"]) return ![item[@"genre"] length];
        if ([name hasPrefix:@"Folder · "])
            return [item[@"collections"] containsObject:[name substringFromIndex:[@"Folder · " length]]];
        return [name isEqual:item[@"genre"]];
    }]];
    filtered=[filtered sortedArrayUsingComparator:^NSComparisonResult(CaraLibraryGame* a,CaraLibraryGame* b) {
        NSComparisonResult order=NSOrderedSame;
        if (most) order=[info[b.url][@"playSeconds"] compare:info[a.url][@"playSeconds"]];
        else if (self->sortRecent || tab==2)
            order=[info[b.url][@"lastPlayed"]?:NSDate.distantPast compare:info[a.url][@"lastPlayed"]?:NSDate.distantPast];
        if (order==NSOrderedSame) order=[[self displayTitleForGame:a] localizedStandardCompare:[self displayTitleForGame:b]];
        return order==NSOrderedSame?[a.url.path compare:b.url.path]:order;
    }];
    countLabel.text=[NSString stringWithFormat:@"%@ · %lu",collectionName?:(tab==1?@"Favorites":tab==2?@"Recently played":@"Collection"),(unsigned long)filtered.count];
    filterButton.tintColor=collectionName?CaraAccent():UIColor.secondaryLabelColor;
    filterButton.accessibilityValue=collectionName?:@"All games";
    [self updateContinueCard];
    const BOOL phoneWelcome=self.traitCollection.userInterfaceIdiom==UIUserInterfaceIdiomPhone &&
        games && !games.count && tab==0 && !query.length;
    footerAdd.hidden=phoneWelcome;
    playSummary.hidden=total<=0;
    playSummary.text=[NSString stringWithFormat:@"%@ played across your library",CaraPlayDuration(total)];
    syncLabel.text=self.syncDetail?:(phoneWelcome?nil:@"Add games from Files. Your saves stay on this device.");
    [collection reloadData]; [self.view setNeedsLayout];
    if (phoneWelcome) collection.backgroundView=[self phoneLibraryWelcome];
    else if(!filtered.count) { UILabel* empty=[UILabel new]; empty.text=games.count?@"No games match this view.":@"Your collection starts here.\nAdd a game or choose your ROMs folder."; empty.numberOfLines=0; empty.textAlignment=NSTextAlignmentCenter; empty.textColor=UIColor.secondaryLabelColor; collection.backgroundView=empty; }
    else collection.backgroundView=nil;
}
- (void)updateSearchResultsForSearchController:(UISearchController*)controller { [self filterGames]; }
- (void)invalidateArtworkRequests {
    ++artworkGeneration;
    [pendingArtwork removeAllObjects];
}
- (void)artwork:(CaraLibraryGame*)game completion:(void(^)(NSDictionary*))apply {
    NSString* key=ArtworkCacheKey(game);
    NSDictionary* cached=[artworkCache objectForKey:key];
    if(cached) {
        apply(cached);
        NSDate* retry=cached[@"retryAfter"];
        if(!retry || retry.timeIntervalSinceNow>0) return;
    }
    // Library refreshes, details and the recent-game tile share one request.
    if(pendingArtwork[key]) { [pendingArtwork[key] addObject:[apply copy]]; return; }
    pendingArtwork[key]=[NSMutableArray arrayWithObject:[apply copy]];
    NSString* titleOverride=[self.store displayTitleOverrideForGame:game.url];
    unsigned generation=artworkGeneration.load();
    dispatch_async(artworkDiskQueue,^{ @autoreleasepool {
        if(generation!=self->artworkGeneration.load()) return;
        NSMutableDictionary* metadata=[(ReadGameArtwork(game)?:@{}) mutableCopy];
        NSString* originalTitle=metadata[@"title"]?:game.title;
        metadata[@"title"]=titleOverride?:originalTitle;
        NSDictionary* local=[self->artworkStore localArtworkForURL:game.url];
        void (^publish)(NSDictionary*,BOOL)=^(NSDictionary* art,BOOL complete) {
            NSMutableDictionary* value=[metadata mutableCopy];
            if(art[@"cover"]) value[@"image"]=art[@"cover"];
            if(art[@"hero"]) value[@"hero"]=art[@"hero"];
            if(!art[@"cover"] || !art[@"hero"])
                value[@"retryAfter"]=[NSDate dateWithTimeIntervalSinceNow:60];
            NSUInteger cost=0;
            for(NSString* field in @[@"image",@"hero"]) {
                UIImage* image=value[field];
                if(image.CGImage) cost+=CGImageGetBytesPerRow(image.CGImage)*CGImageGetHeight(image.CGImage);
            }
            dispatch_async(dispatch_get_main_queue(),^{
                if(generation!=self->artworkGeneration.load()) return;
                [self->artworkCache setObject:value forKey:key cost:cost];
                NSArray* listeners=[self->pendingArtwork[key] copy];
                if(complete) [self->pendingArtwork removeObjectForKey:key];
                for(void (^listener)(NSDictionary*) in listeners) listener(value);
            });
        };
        BOOL ready=local[@"cover"] && local[@"hero"];
        publish(local,ready);
        if(!ready) dispatch_async(self->artworkQueue,^{ @autoreleasepool {
            if(generation!=self->artworkGeneration.load()) return;
            publish([self->artworkStore artworkForURL:game.url title:originalTitle local:local],YES);
        } });
    } });
}
- (NSInteger)collectionView:(UICollectionView*)view numberOfItemsInSection:(NSInteger)section { return filtered.count; }
- (UICollectionViewCell*)collectionView:(UICollectionView*)view cellForItemAtIndexPath:(NSIndexPath*)path {
    CaraGameCell* cell=[view dequeueReusableCellWithReuseIdentifier:@"game" forIndexPath:path]; CaraLibraryGame* game=filtered[path.item]; [cell configure:game]; NSString* key=cell.gameKey; cell.titleLabel.hidden=[NSUserDefaults.standardUserDefaults boolForKey:@"libraryHideTitles"];
    NSDictionary* metadata=[self.store metadataForGame:game.url];
    BOOL favorite=[metadata[@"favorite"] boolValue];
    NSString* scope=CaraPlayerReport(CaraCurrentTitleID(metadata,game.modified,game.fileSize) ?: game.reportID)[@"title"];
    cell.subtitle.text=scope ? (favorite ? [@"★ " stringByAppendingString:scope] : scope)
                             : (favorite ? @"★ Favorite" : @"Nintendo 3DS");
    NSString* duration=CaraPlayDuration([metadata[@"playSeconds"] doubleValue]);
    if (!scope && (duration.length || [metadata[@"genre"] length])) {
        NSString* genre=metadata[@"genre"]?:@"";
        cell.subtitle.text=[NSString stringWithFormat:@"%@%@%@%@",favorite?@"★ ":@"",genre,
                            genre.length && duration.length?@" · ":@"",duration];
    }
    cell.titleLabel.text=[self displayTitleForGame:game];
    cell.accessibilityLabel=[NSString stringWithFormat:@"%@, %@",cell.titleLabel.text,cell.subtitle.text];
    [self artwork:game completion:^(NSDictionary* m) {
        if(![cell.gameKey isEqual:key] || !m.count) return;
        cell.artwork.image=m[@"image"];
        cell.monogram.hidden=cell.artwork.image!=nil;
        cell.titleLabel.text=m[@"title"];
        cell.accessibilityLabel=[NSString stringWithFormat:@"%@, %@",cell.titleLabel.text,cell.subtitle.text];
    }]; return cell;
}
- (void)collectionView:(UICollectionView*)view didSelectItemAtIndexPath:(NSIndexPath*)path { [self showDetails:filtered[path.item]]; }
- (UICollectionView*)controllerGrid { return collection; }
- (void)toggleControllerSort {
    sortRecent=!sortRecent;
    [self filterGames];
}
- (void)openRecent {
    if (!recent || !heroPlay.enabled) return;
    CaraMenuSound(@"launch");
    if ([self liveRecent]) { if (self.resumeGame) self.resumeGame(); return; }
    if (checkpoint) {
        NSDictionary* current=self.statesForGame?CaraNewestCheckpoint(self.statesForGame(recent.url)):nil;
        if (![current[@"date"] isEqual:checkpoint[@"date"]] ||
            ![current[@"filename"]?:@"" isEqual:checkpoint[@"filename"]?:@""]) {
            [self refreshCheckpoints];
            return;
        }
        if (current[@"filename"] && self.startFromState) {
            self.startFromState(recent.url,current[@"filename"]);
            return;
        }
    }
    if (self.openGame) self.openGame(recent.url);
}
- (UISegmentedControl*)controllerTabs { return tabs; }
- (UIButton*)controllerContinue { return hero.hidden?nil:heroPlay; }
- (void)showDetails:(CaraLibraryGame*)game {
    CaraMenuSound(@"select");
    CaraSettingsController* details=[CaraSettingsController new]; details.title=@"Game details"; details.usesLibraryAppearance=YES; __weak CaraLibraryController* owner=self;
    NSString* displayTitle=[self displayTitleForGame:game];
    NSMutableArray* rows=[NSMutableArray new]; NSDictionary* info=[self.store metadataForGame:game.url];
    NSString* gameSummary=[NSByteCountFormatter stringFromByteCount:game.fileSize countStyle:NSByteCountFormatterCountStyleFile];
    NSString* duration=CaraPlayDuration([info[@"playSeconds"] doubleValue]);
    if (duration.length) {
        NSInteger launches=[info[@"launchCount"] integerValue];
        gameSummary=[gameSummary stringByAppendingFormat:@"\n%@ played · %ld %@",duration,long(launches),launches==1?@"launch":@"launches"];
    }
    NSMutableDictionary* header=[@{@"title":displayTitle,@"subtitle":gameSummary,@"gameHeader":@YES} mutableCopy];
    [rows addObject:header];
    BOOL active=self.canResume && [game.url.URLByStandardizingPath isEqual:self.activeGameURL.URLByStandardizingPath];
    if(active) [rows addObject:@{@"title":@"Resume game",@"sound":@"launch",@"symbol":@"play.fill",@"action":^{ if(owner.resumeGame) owner.resumeGame(); }}];
    NSArray* states=self.statesForGame?self.statesForGame(game.url):@[];
    NSDictionary* latest=nil;
    NSDictionary* suspended=nil;
    NSDictionary* automatic=nil;
    for (NSDictionary* record in states) {
        if (![record[@"compatible"] boolValue] || [record[@"history"] boolValue]) continue;
        if ([record[@"automatic"] boolValue]) automatic=record;
        else if ([record[@"suspended"] boolValue]) suspended=record;
        else if (!latest) latest=record;
    }
    if (!active && automatic) {
        [rows addObject:@{@"title":@"Resume game",@"subtitle":automatic[@"subtitle"]?:@"",
            @"sound":@"launch",@"symbol":@"play.fill",
            @"action":^{ if(owner.openGame) owner.openGame(game.url); }}];
    }
    if (!active && suspended) {
        NSString* filename=suspended[@"filename"];
        [rows addObject:@{@"title":@"Resume suspended game",@"subtitle":suspended[@"subtitle"]?:@"",
            @"sound":@"launch",@"symbol":@"play.fill",
            @"action":^{ if(owner.startFromState) owner.startFromState(game.url,filename); }}];
    }
    if(!active && latest) { NSString* filename=latest[@"filename"]; [rows addObject:@{@"title":@"Resume latest state",@"sound":@"launch",@"symbol":@"play.fill",@"action":^{ if(owner.startFromState) owner.startFromState(game.url,filename); }}]; }
    const BOOL offerFreshStart=active || latest || suspended || automatic;
    [rows addObject:@{@"title":offerFreshStart?@"Start from beginning":@"Start game",
        @"subtitle":@"Keeps in-game saves and numbered slots.",@"sound":@"launch",@"symbol":@"play",@"action":^{
            if (offerFreshStart && owner.startFresh) owner.startFresh(game.url);
            else if (owner.openGame) owner.openGame(game.url);
        }}];
    NSArray* playRows=[rows copy];
    [rows removeAllObjects];
    [rows addObject:@{@"title":@"Favorite",@"symbol":@"star",@"value":info[@"favorite"]?:@NO,@"change":^(BOOL value) { CaraMenuSound(@"favorite"); [owner.store setFavorite:value game:game.url]; [owner filterGames]; }}];
    __weak CaraSettingsController* roomDetails=details;
    if (self.checkGameFile) [rows addObject:@{@"title":@"Check File",@"symbol":@"doc.text.magnifyingglass",@"keepOpen":@YES,
        @"subtitle":@"Check for missing data, encryption issues or an unsupported format.",
        @"action":^{ if (owner.checkGameFile) owner.checkGameFile(game.url, roomDetails); }}];
#if defined(CARA_IOS_ONLINE_ROOMS) && !defined(CARA_IOS_DISABLE_PUBLIC_SHARING)
    if (self.onlineRooms) [rows addObject:@{@"title":@"Online Rooms",@"symbol":@"globe",@"keepOpen":@YES,
        @"subtitle":active ? @"Create or browse rooms for this game." : @"Open this game to verify its hash and version.",
        @"action":^{ if (owner.onlineRooms) owner.onlineRooms(game.url, roomDetails.navigationController); }}];
#endif
    [rows addObject:@{@"title":@"Collections",@"symbol":@"folder",
                      @"subtitle":[info[@"collections"] count]?[info[@"collections"] componentsJoinedByString:@", "]:@"Add to a collection",
                      @"action":^{ [owner editCollections:game]; }}];
    [rows addObject:@{@"title":@"Genre",@"symbol":@"tag",@"subtitle":[info[@"genre"] length]?info[@"genre"]:@"No genre",
                      @"action":^{ [owner chooseGenre:game]; }}];
    NSMutableArray* sections=[NSMutableArray arrayWithObject:@{@"title":@"Library",@"rows":rows}]; NSMutableArray* stateRows=[NSMutableArray new];
    for(NSDictionary* record in states) { if ([record[@"suspended"] boolValue] || [record[@"automatic"] boolValue]) continue; NSMutableDictionary* row=[@{@"title":record[@"title"]?:@"Save state",@"subtitle":record[@"subtitle"]?:@"",@"symbol":@"clock.arrow.circlepath",@"enabled":record[@"compatible"]?:@NO} mutableCopy]; if(record[@"preview"]) row[@"preview"]=record[@"preview"]; if([record[@"compatible"] boolValue] && self.startFromState) { row[@"sound"]=@"launch"; row[@"action"]=^{ if(owner.startFromState) owner.startFromState(game.url,record[@"filename"]); }; } [stateRows addObject:row]; }
    if (stateRows.count) [sections addObject:@{@"title":@"Save states",@"rows":stateRows}];
    [sections addObject:@{@"title":@"Help",@"rows":@[
        @{@"title":@"Report a problem",@"symbol":@"text.bubble",@"keepOpen":@YES,
          @"subtitle":@"Add a screenshot and review what you share.",
          @"action":^{
              NSDictionary* metadata=[owner.store metadataForGame:game.url];
              NSString* key=CaraCurrentTitleID(metadata,game.modified,game.fileSize) ?: game.reportID;
              CaraShowReport(roomDetails,key,nil,nil,[owner reportTitleForURL:game.url]);
          }}
    ]}];
    if(self.gameSettings) [sections addObject:@{@"title":@"Preferences",@"rows":@[@{@"title":@"Game settings",@"symbol":@"slider.horizontal.3",@"keepOpen":@YES,@"action":^{ if(owner.gameSettings) owner.gameSettings(game.url); }}]}];
    [sections addObject:@{@"title":@"Manage game",@"rows":@[
        @{@"title":@"Rename…",@"symbol":@"pencil",@"action":^{ [owner renameGame:game]; }},
        @{@"title":@"Clear game settings",@"symbol":@"arrow.counterclockwise",@"action":^{ [owner confirmGame:game operation:@"settings"]; }},
        @{@"title":@"Remove from library…",@"symbol":@"minus.circle",@"destructive":@YES,@"action":^{ [owner confirmGame:game operation:@"remove"]; }},
        @{@"title":@"Delete game file…",@"symbol":@"trash",@"destructive":@YES,@"action":^{ [owner confirmGame:game operation:@"delete"]; }}]}];
    [sections addObject:@{@"title":@"Artwork",@"footer":@"Covers and screenshots from Libretro are cached on this device. Custom images take priority.",@"rows":@[
        @{@"title":@"Browse covers…",@"symbol":@"photo",@"action":^{ [owner browseArtwork:game hero:NO]; }},
        @{@"title":@"Browse backgrounds…",@"symbol":@"photo.on.rectangle",@"action":^{ [owner browseArtwork:game hero:YES]; }},
        @{@"title":@"Choose cover from Files…",@"symbol":@"photo",@"action":^{ [owner chooseArtwork:game hero:NO]; }},
        @{@"title":@"Choose background from Files…",@"symbol":@"photo.on.rectangle",@"action":^{ [owner chooseArtwork:game hero:YES]; }},
        @{@"title":@"Use automatic artwork",@"symbol":@"arrow.counterclockwise",@"action":^{ [owner resetArtwork:game]; }}]}];
    // Re-evaluate identification after Check File completes. Build new rows
    // so UIKit can finish laying out the previous data before the reload.
    details.sectionsProvider=^NSArray* {
        NSDictionary* metadata=[owner.store metadataForGame:game.url];
        NSString* titleID=CaraCurrentTitleID(metadata,game.modified,game.fileSize) ?: game.reportID;
        NSMutableArray* result=[sections mutableCopy];
        NSMutableArray* updated=[playRows mutableCopy];
        NSMutableDictionary* verdict=[CaraPlayerReport(titleID) mutableCopy];
        if (verdict) {
            if ([verdict[@"playable"] boolValue]) verdict[@"tint"]=UIColor.systemGreenColor;
        } else {
            verdict=[@{@"title":titleID ? @"Not tested yet" : @"Check compatibility",
                       @"symbol":@"questionmark.circle"} mutableCopy];
            if (!titleID && owner.checkGameFile) {
                verdict[@"keepOpen"]=@YES;
                verdict[@"action"]=[^{ if (owner.checkGameFile) owner.checkGameFile(game.url,roomDetails); } copy];
            }
        }
        verdict[@"gameStatus"]=@YES;
        [updated insertObject:verdict atIndex:1];
        [result insertObject:@{@"title":@"Compatibility",@"rows":updated} atIndex:0];
        return result;
    };
    [details loadViewIfNeeded];
    [self artwork:game completion:^(NSDictionary* metadata) {
        if (metadata[@"image"]) header[@"cover"]=metadata[@"image"];
        if (metadata[@"hero"]) header[@"background"]=metadata[@"hero"];
        if ([metadata[@"title"] length]) header[@"title"]=metadata[@"title"];
        [roomDetails refresh];
    }];
    UINavigationController* nav=[[UINavigationController alloc] initWithRootViewController:details]; nav.modalPresentationStyle=UIModalPresentationPageSheet; nav.preferredContentSize=CGSizeMake(620,850); nav.sheetPresentationController.detents=@[UISheetPresentationControllerDetent.largeDetent]; nav.sheetPresentationController.prefersGrabberVisible=YES; nav.sheetPresentationController.preferredCornerRadius=28;
    [self presentViewController:nav animated:YES completion:nil];
}
- (UIContextMenuConfiguration*)collectionView:(UICollectionView*)view contextMenuConfigurationForItemAtIndexPath:(NSIndexPath*)path point:(CGPoint)point {
    CaraMenuSound(@"focus"); CaraLibraryGame* game=filtered[path.item]; __weak CaraLibraryController* owner=self;
    return [UIContextMenuConfiguration configurationWithIdentifier:nil previewProvider:nil actionProvider:^UIMenu*(NSArray* suggested) {
        BOOL favorite=[[owner.store metadataForGame:game.url][@"favorite"] boolValue];
        UIAction* star=[UIAction actionWithTitle:favorite?@"Remove favorite":@"Favorite" image:[UIImage systemImageNamed:@"star"] identifier:nil handler:^(UIAction* a) { CaraMenuSound(@"favorite"); [owner.store setFavorite:!favorite game:game.url]; [owner filterGames]; }];
        UIAction* rename=[UIAction actionWithTitle:@"Rename…" image:[UIImage systemImageNamed:@"pencil"] identifier:nil handler:^(UIAction* a) { [owner renameGame:game]; }];
        UIAction* browseCover=[UIAction actionWithTitle:@"Browse covers…" image:[UIImage systemImageNamed:@"photo"] identifier:nil handler:^(UIAction* a) { [owner browseArtwork:game hero:NO]; }];
        UIAction* browseHero=[UIAction actionWithTitle:@"Browse backgrounds…" image:[UIImage systemImageNamed:@"photo.on.rectangle"] identifier:nil handler:^(UIAction* a) { [owner browseArtwork:game hero:YES]; }];
        UIAction* cover=[UIAction actionWithTitle:@"Choose cover from Files…" image:[UIImage systemImageNamed:@"folder"] identifier:nil handler:^(UIAction* a) { [owner chooseArtwork:game hero:NO]; }];
        UIAction* banner=[UIAction actionWithTitle:@"Choose background from Files…" image:[UIImage systemImageNamed:@"folder"] identifier:nil handler:^(UIAction* a) { [owner chooseArtwork:game hero:YES]; }];
        UIAction* automatic=[UIAction actionWithTitle:@"Use automatic artwork" image:[UIImage systemImageNamed:@"arrow.counterclockwise"] identifier:nil handler:^(UIAction* a) { [owner resetArtwork:game]; }];
        NSMutableArray* actions=[NSMutableArray arrayWithArray:@[star,rename,[UIMenu menuWithTitle:@"Artwork" children:@[browseCover,browseHero,cover,banner,automatic]]]]; for(NSString* operation in @[@"settings",@"remove",@"delete"]) { UIAction* action=[UIAction actionWithTitle:[operation isEqual:@"settings"]?@"Clear game settings…":[operation isEqual:@"remove"]?@"Remove from library…":@"Delete game file…" image:[UIImage systemImageNamed:[operation isEqual:@"settings"]?@"arrow.counterclockwise":@"trash"] identifier:nil handler:^(UIAction* a) { [owner confirmGame:game operation:operation]; }]; if(![operation isEqual:@"settings"]) action.attributes=UIMenuElementAttributesDestructive; [actions addObject:action]; } return [UIMenu menuWithTitle:[owner displayTitleForGame:game]?:game.title children:actions]; }];
}
- (void)renameGame:(CaraLibraryGame*)game {
    UIAlertController* alert=[UIAlertController alertControllerWithTitle:@"Rename game"
        message:@"Changes the name shown in your library." preferredStyle:UIAlertControllerStyleAlert];
    NSString* currentTitle=[self displayTitleForGame:game];
    [alert addTextFieldWithConfigurationHandler:^(UITextField* field) {
        field.text=currentTitle;
        field.placeholder=@"Game name";
        field.accessibilityLabel=@"Game name";
        field.clearButtonMode=UITextFieldViewModeWhileEditing;
    }];
    __weak CaraLibraryController* owner=self;
    __weak UIAlertController* editing=alert;
    [alert addAction:[UIAlertAction cara_actionWithTitle:@"Cancel" style:UIAlertActionStyleCancel handler:nil]];
    if ([self.store displayTitleOverrideForGame:game.url]) {
        [alert addAction:[UIAlertAction cara_actionWithTitle:@"Use original title" style:UIAlertActionStyleDefault
            handler:^(UIAlertAction* action) { [owner saveDisplayTitle:nil game:game]; }]];
    }
    [alert addAction:[UIAlertAction cara_actionWithTitle:@"Save" style:UIAlertActionStyleDefault
        handler:^(UIAlertAction* action) { [owner saveDisplayTitle:editing.textFields.firstObject.text game:game]; }]];
    [self presentViewController:alert animated:YES completion:nil];
}
- (void)saveDisplayTitle:(NSString*)title game:(CaraLibraryGame*)game {
    [self.store setDisplayTitle:title forGame:game.url];
    [self invalidateArtworkRequests];
    [artworkCache removeObjectForKey:ArtworkCacheKey(game)];
    [self filterGames];
}
- (void)browseArtwork:(CaraLibraryGame*)game hero:(BOOL)isHero {
    // Skip queued automatic image lookups while the user is making a choice.
    [self invalidateArtworkRequests];
    CaraArtworkBrowser* browser=[[CaraArtworkBrowser alloc] initWithStore:artworkStore queue:artworkQueue
        game:game.url title:[self displayTitleForGame:game] hero:isHero];
    __weak CaraLibraryController* owner=self;
    browser.finished=^(BOOL changed) {
        CaraLibraryController* library=owner;
        if (!library) return;
        if (changed) [library->artworkCache removeObjectForKey:ArtworkCacheKey(game)];
        [library filterGames];
    };
    UINavigationController* nav=[[UINavigationController alloc] initWithRootViewController:browser];
    nav.modalPresentationStyle=UIModalPresentationPageSheet;
    nav.modalInPresentation=YES;
    nav.view.tintColor=CaraAccent();
    nav.sheetPresentationController.detents=@[UISheetPresentationControllerDetent.largeDetent];
    [self presentViewController:nav animated:YES completion:nil];
}
- (void)chooseArtwork:(CaraLibraryGame*)game hero:(BOOL)isHero {
    artworkImportGame=game; artworkImportHero=isHero;
    UIDocumentPickerViewController* picker=[[UIDocumentPickerViewController alloc] initForOpeningContentTypes:@[UTTypeImage] asCopy:YES];
    picker.delegate=self; picker.allowsMultipleSelection=NO; [self presentViewController:picker animated:YES completion:nil];
}
- (void)documentPickerWasCancelled:(UIDocumentPickerViewController*)controller { artworkImportGame=nil; }
- (void)documentPicker:(UIDocumentPickerViewController*)controller didPickDocumentsAtURLs:(NSArray<NSURL*>*)urls {
    CaraLibraryGame* game=artworkImportGame; BOOL isHero=artworkImportHero; artworkImportGame=nil;
    if(!game || !urls.count) return;
    dispatch_async(artworkQueue,^{ @autoreleasepool {
        NSError* error=nil; BOOL success=[self->artworkStore importImage:urls.firstObject forGame:game.url hero:isHero error:&error];
        dispatch_async(dispatch_get_main_queue(),^{
            [self->artworkCache removeObjectForKey:ArtworkCacheKey(game)]; [self invalidateArtworkRequests];
            if(success) [self filterGames];
            else { UIAlertController* alert=[UIAlertController alertControllerWithTitle:@"Couldn’t import artwork" message:error.localizedDescription preferredStyle:UIAlertControllerStyleAlert]; [alert addAction:[UIAlertAction cara_actionWithTitle:@"OK" style:UIAlertActionStyleDefault handler:nil]]; [self presentViewController:alert animated:YES completion:nil]; }
        });
    } });
}
- (void)resetArtwork:(CaraLibraryGame*)game {
    dispatch_async(artworkQueue,^{ [self->artworkStore removeOverridesForGame:game.url]; dispatch_async(dispatch_get_main_queue(),^{ [self->artworkCache removeObjectForKey:ArtworkCacheKey(game)]; [self invalidateArtworkRequests]; [self filterGames]; }); });
}
- (void)confirmGame:(CaraLibraryGame*)game operation:(NSString*)operation {
    BOOL deleteFile=[operation isEqual:@"delete"], settings=[operation isEqual:@"settings"];
    if(deleteFile && (self.gameFileInUse?self.gameFileInUse(game.url):(self.canResume && [game.url.URLByStandardizingPath isEqual:self.activeGameURL.URLByStandardizingPath]))) { UIAlertController* active=[UIAlertController alertControllerWithTitle:@"Stop this game first" message:@"Stop the running game from the game menu before deleting its file." preferredStyle:UIAlertControllerStyleAlert]; [active addAction:[UIAlertAction cara_actionWithTitle:@"OK" style:UIAlertActionStyleDefault handler:nil]]; [self presentViewController:active animated:YES completion:nil]; return; }
    UIAlertController* alert=[UIAlertController alertControllerWithTitle:settings?@"Clear game settings?":deleteFile?@"Delete game file?":@"Remove from library?" message:settings?@"This game’s emulation overrides and controller layout will be reset. Saves and states are kept.":deleteFile?[NSString stringWithFormat:@"Permanently delete %@ from its original location? In-game saves and save states are kept.",game.url.lastPathComponent]:@"The game file, in-game saves, and save states are kept. Add the game from Files to show it again." preferredStyle:UIAlertControllerStyleAlert];
    [alert addAction:[UIAlertAction cara_actionWithTitle:@"Cancel" style:UIAlertActionStyleCancel handler:^(UIAlertAction* a) { CaraMenuSound(@"cancel"); }]];
    [alert addAction:[UIAlertAction cara_actionWithTitle:settings?@"Clear settings":deleteFile?@"Delete game file":@"Remove from library" style:UIAlertActionStyleDestructive handler:^(UIAlertAction* a) { CaraMenuSound(@"confirm"); if(settings) { if(self.clearGameSettings) self.clearGameSettings(game.url); } else if(deleteFile) { if(self.gameFileInUse && self.gameFileInUse(game.url)) return; NSError* error=nil; if(![self.store deleteGameFile:game.url error:&error]) { UIAlertController* failure=[UIAlertController alertControllerWithTitle:@"Couldn’t delete game" message:error.localizedDescription preferredStyle:UIAlertControllerStyleAlert]; [failure addAction:[UIAlertAction cara_actionWithTitle:@"OK" style:UIAlertActionStyleDefault handler:nil]]; [self presentViewController:failure animated:YES completion:nil]; } } else [self.store removeGame:game.url]; [self reloadLibrary]; }]]; [self presentViewController:alert animated:YES completion:nil];
}
- (void)settingsTapped { CaraMenuSound(@"select"); if(self.showSettings) self.showSettings(); }
- (void)addTapped {
    CaraMenuSound(@"select");
    UIAlertController* sheet=[UIAlertController alertControllerWithTitle:@"Add games" message:@"Games stay in their original location." preferredStyle:UIAlertControllerStyleActionSheet];
    [sheet addAction:[UIAlertAction cara_actionWithTitle:@"Open game from Files…" style:UIAlertActionStyleDefault handler:^(UIAlertAction* a) { if(self.addGame) self.addGame(); }]]; [sheet addAction:[UIAlertAction cara_actionWithTitle:@"Choose ROMs folder…" style:UIAlertActionStyleDefault handler:^(UIAlertAction* a) { if(self.chooseFolder) self.chooseFolder(); }]]; [sheet addAction:[UIAlertAction cara_actionWithTitle:@"Cancel" style:UIAlertActionStyleCancel handler:^(UIAlertAction* a) { CaraMenuSound(@"cancel"); }]]; sheet.popoverPresentationController.sourceView=self.view; sheet.popoverPresentationController.sourceRect=CGRectMake(30,self.view.bounds.size.height-40,1,1); [self presentViewController:sheet animated:YES completion:nil];
}
- (void)setSyncDetail:(NSString*)value { _syncDetail=[value copy]; syncLabel.text=value; }
- (void)suspendArtwork { heroBackground.image=nil; librarySuspended=YES; reloadPending=NO; ++checkpointGeneration; [self invalidateArtworkRequests]; }
@end

@interface CaraSliderCell : UITableViewCell
- (void)configure:(NSDictionary*)row enabled:(BOOL)enabled tint:(UIColor*)tint;
@end
@implementation CaraSliderCell
- (void)configure:(NSDictionary*)row enabled:(BOOL)enabled tint:(UIColor*)tint {
    NSDictionary* spec=row[@"slider"];
    UILabel* title=[UILabel new]; title.text=row[@"title"]; title.font=[UIFont preferredFontForTextStyle:UIFontTextStyleBody]; title.adjustsFontForContentSizeCategory=YES; title.numberOfLines=0;
    UILabel* value=[UILabel new]; value.font=[UIFont monospacedDigitSystemFontOfSize:16 weight:UIFontWeightSemibold]; value.textAlignment=NSTextAlignmentRight; value.accessibilityElementsHidden=YES;
    title.textColor=value.textColor=enabled?UIColor.labelColor:UIColor.tertiaryLabelColor;
    UISlider* slider=[UISlider new]; slider.minimumValue=[spec[@"min"] floatValue]; slider.maximumValue=[spec[@"max"] floatValue]; slider.value=[spec[@"value"] floatValue]; slider.enabled=enabled; slider.minimumTrackTintColor=tint; slider.accessibilityLabel=row[@"title"];
    const float step=MAX(1,[spec[@"step"] floatValue]);
    value.text=[NSString stringWithFormat:@"%.0f%%",slider.value]; slider.accessibilityValue=value.text;
    __weak UISlider* weakSlider=slider; __weak UILabel* weakValue=value;
    [slider addAction:[UIAction actionWithHandler:^(UIAction* action) {
        UISlider* control=weakSlider; if (!control) return;
        const float rounded=MAX(control.minimumValue,MIN(control.maximumValue,std::round(control.value/step)*step)); control.value=rounded;
        weakValue.text=[NSString stringWithFormat:@"%.0f%%",rounded]; control.accessibilityValue=weakValue.text;
        void(^change)(double)=row[@"sliderChange"]; if (change) change(rounded);
    }] forControlEvents:UIControlEventValueChanged];
    UIStackView* heading=[[UIStackView alloc] initWithArrangedSubviews:@[title,value]]; heading.spacing=12;
    [value setContentHuggingPriority:UILayoutPriorityRequired forAxis:UILayoutConstraintAxisHorizontal]; [value setContentCompressionResistancePriority:UILayoutPriorityRequired forAxis:UILayoutConstraintAxisHorizontal];
    UILabel* detail=[UILabel new]; detail.text=row[@"subtitle"]; detail.font=[UIFont preferredFontForTextStyle:UIFontTextStyleCaption1]; detail.adjustsFontForContentSizeCategory=YES; detail.textColor=UIColor.secondaryLabelColor; detail.numberOfLines=0;
    UIStackView* body=[[UIStackView alloc] initWithArrangedSubviews:@[heading,slider,detail]]; body.axis=UILayoutConstraintAxisVertical; body.spacing=6; body.translatesAutoresizingMaskIntoConstraints=NO;
    [self.contentView addSubview:body]; [NSLayoutConstraint activateConstraints:@[[body.leadingAnchor constraintEqualToAnchor:self.contentView.layoutMarginsGuide.leadingAnchor],[body.trailingAnchor constraintEqualToAnchor:self.contentView.layoutMarginsGuide.trailingAnchor],[body.topAnchor constraintEqualToAnchor:self.contentView.topAnchor constant:14],[body.bottomAnchor constraintEqualToAnchor:self.contentView.bottomAnchor constant:-14]]];
    self.selectionStyle=UITableViewCellSelectionStyleNone;
}
@end

static UIImage* CaraThemePreview(NSInteger style) {
    UIGraphicsImageRenderer* renderer=[[UIGraphicsImageRenderer alloc] initWithSize:CGSizeMake(100,65)];
    return [renderer imageWithActions:^(UIGraphicsImageRendererContext* context) {
        BOOL dark=style==2; [(dark?[UIColor colorWithWhite:.16 alpha:1]:[UIColor colorWithWhite:.96 alpha:1]) setFill]; [[UIBezierPath bezierPathWithRoundedRect:CGRectMake(0,0,100,65) cornerRadius:8] fill];
        [[CaraAccent() colorWithAlphaComponent:.45] setFill]; [[UIBezierPath bezierPathWithRoundedRect:CGRectMake(8,17,84,22) cornerRadius:4] fill];
        [CaraAccent() setFill]; [[UIBezierPath bezierPathWithRoundedRect:CGRectMake(8,7,25,5) cornerRadius:2] fill];
        NSArray* colors=@[CaraAccent(),UIColor.systemOrangeColor,UIColor.systemPurpleColor,UIColor.systemGreenColor]; for(NSUInteger i=0;i<4;++i) { [[colors[i] colorWithAlphaComponent:.45] setFill]; [[UIBezierPath bezierPathWithRoundedRect:CGRectMake(8+i*22,45,18,14) cornerRadius:3] fill]; }
        if(style==0) { [[UIColor colorWithWhite:.12 alpha:.65] setFill]; UIBezierPath* half=[UIBezierPath bezierPath]; [half moveToPoint:CGPointMake(100,0)]; [half addLineToPoint:CGPointMake(100,65)]; [half addLineToPoint:CGPointMake(25,65)]; [half closePath]; [half fill]; }
    }];
}
@implementation CaraSettingsController {
    BOOL completed;
    BOOL updatingAppIcon;
    UIStackView* sidebar;
    UIScrollView* sidebarScroll;
    NSString* selectedCategory;
    NSArray* visibleSections;
}
- (instancetype)init { return [super init]; }
- (void)viewDidLoad {
    [super viewDidLoad]; if (!self.title.length) self.title=@"Settings"; self.view.backgroundColor=CaraBackground(); self.view.tintColor=(self.categorized || self.usesLibraryAppearance)?CaraAccent():CaraOrange();
    self.tableView=[[UITableView alloc] initWithFrame:CGRectZero style:UITableViewStyleInsetGrouped]; self.tableView.dataSource=self; self.tableView.delegate=self; self.tableView.backgroundColor=UIColor.clearColor; [self.view addSubview:self.tableView];
    __weak CaraSettingsController* weakSettings=self;
    if(self.categorized) {
        selectedCategory=@"General"; sidebar=[UIStackView new]; sidebar.axis=UILayoutConstraintAxisVertical; sidebar.spacing=10;
        for(NSString* category in [self settingCategories]) { UIButton* button=[UIButton buttonWithType:UIButtonTypeSystem]; UIButtonConfiguration* config=[UIButtonConfiguration tintedButtonConfiguration]; config.image=[UIImage systemImageNamed:@{@"General":@"gearshape",@"Appearance":@"paintpalette",@"Advanced":@"slider.horizontal.3",@"Display":@"display",@"Audio":@"speaker.wave.2",@"Controls":@"gamecontroller",@"Library & storage":@"externaldrive",@"Save data":@"sdcard",@"Local multiplayer":@"antenna.radiowaves.left.and.right",@"About Cara":@"info.circle"}[category]]; config.imagePadding=12; button.configuration=config; [button setTitle:category forState:UIControlStateNormal]; button.contentHorizontalAlignment=UIControlContentHorizontalAlignmentLeading; [button.heightAnchor constraintEqualToConstant:52].active=YES; [button addAction:[UIAction actionWithHandler:^(UIAction* action) { CaraSettingsController* controller=weakSettings; if(controller) { CaraMenuSound(@"select"); controller->selectedCategory=category; [controller refresh]; } }] forControlEvents:UIControlEventTouchUpInside]; [sidebar addArrangedSubview:button]; } sidebarScroll=[UIScrollView new]; [sidebarScroll addSubview:sidebar]; [self.view addSubview:sidebarScroll];
        self.navigationItem.leftBarButtonItem=[[UIBarButtonItem alloc] initWithTitle:@"Categories" style:UIBarButtonItemStylePlain target:self action:@selector(chooseCategory)];
    }
    [self updateVisibleSections];
    self.tableView.rowHeight=UITableViewAutomaticDimension; self.tableView.estimatedRowHeight=62;
    self.navigationItem.rightBarButtonItem=[[UIBarButtonItem alloc] initWithBarButtonSystemItem:UIBarButtonSystemItemDone target:self action:@selector(done)];
}
- (void)viewWillAppear:(BOOL)animated {
    [super viewWillAppear:animated];
    if(self.categorized || self.usesLibraryAppearance) self.navigationController.view.tintColor=CaraAccent();
}
- (void)viewDidLayoutSubviews {
    [super viewDidLayoutSubviews];
    BOOL wide=self.categorized && self.view.bounds.size.width>=800;
    CGFloat left=wide?260:0;
    sidebarScroll.hidden=!wide;
    CGFloat top=self.view.safeAreaInsets.top+24;
    CGFloat available=MAX(0,self.view.bounds.size.height-top-self.view.safeAreaInsets.bottom-24);
    CGFloat count=sidebar.arrangedSubviews.count;
    CGFloat contentHeight=count*52+MAX(0,count-1)*sidebar.spacing;
    sidebarScroll.frame=CGRectMake(20,top,220,available);
    sidebar.frame=CGRectMake(0,0,220,contentHeight);
    sidebarScroll.contentSize=CGSizeMake(220,contentHeight);
    self.tableView.frame=CGRectMake(left,0,self.view.bounds.size.width-left,self.view.bounds.size.height);
}
- (NSArray<NSString*>*)settingCategories {
    NSMutableArray<NSString*>* names = [@[@"General", @"Appearance",
        @"Controls", @"Library & storage", @"Local multiplayer", @"Advanced", @"About Cara"] mutableCopy];
    for (NSDictionary* section in self.sections) {
        if ([section[@"title"] isEqual:@"Display"]) {
            [names insertObject:@"Display" atIndex:1];
            break;
        }
    }
    return names;
}
- (void)stepCategory:(NSInteger)step {
    NSArray* categories=[self settingCategories];
    NSInteger count=categories.count;
    NSInteger index=[categories indexOfObject:selectedCategory];
    if (!count || index==NSNotFound) return;
    selectedCategory=categories[(index+step+count)%count];
    [self refresh];
    [self.tableView setContentOffset:CGPointMake(0,-self.tableView.adjustedContentInset.top)];
}
- (void)chooseCategory {
    UIAlertController* menu=[UIAlertController alertControllerWithTitle:@"Settings" message:nil preferredStyle:UIAlertControllerStyleActionSheet]; for(NSString* name in [self settingCategories]) [menu addAction:[UIAlertAction cara_actionWithTitle:name style:UIAlertActionStyleDefault handler:^(UIAlertAction* a) { self->selectedCategory=name; [self refresh]; }]]; [menu addAction:[UIAlertAction cara_actionWithTitle:@"Cancel" style:UIAlertActionStyleCancel handler:^(UIAlertAction* a) { CaraMenuSound(@"cancel"); }]]; menu.popoverPresentationController.barButtonItem=self.navigationItem.leftBarButtonItem; [self presentViewController:menu animated:YES completion:nil];
}
- (void)changeAppIcon:(NSString*)iconName {
    UIApplication* app=UIApplication.sharedApplication;
    if (updatingAppIcon || !app.supportsAlternateIcons || app.applicationState!=UIApplicationStateActive)
        return;
    updatingAppIcon=YES;
    [self refresh];
    __weak CaraSettingsController* owner=self;
    [app setAlternateIconName:iconName completionHandler:^(NSError* error) {
        dispatch_async(dispatch_get_main_queue(), ^{
            CaraSettingsController* settings=owner;
            if (!settings) return;
            settings->updatingAppIcon=NO;
            [settings refresh];
            if (error && settings.viewIfLoaded.window) {
                UIAlertController* alert=[UIAlertController alertControllerWithTitle:@"Couldn’t change app icon"
                    message:error.localizedDescription preferredStyle:UIAlertControllerStyleAlert];
                [alert addAction:[UIAlertAction cara_actionWithTitle:@"OK" style:UIAlertActionStyleDefault handler:nil]];
                [settings presentViewController:alert animated:YES completion:nil];
            }
        });
    }];
}
- (NSArray<NSDictionary*>*)appIconRows {
    UIApplication* app=UIApplication.sharedApplication;
    if (!app.supportsAlternateIcons) return @[];
    NSArray<NSString*>* names=@[@"AppIcon",@"AppIconSilver",@"AppIconAmber",@"AppIconLime",@"AppIconOnyx"];
    NSArray<NSString*>* titles=@[@"Citrus (Default)",@"Silver",@"Amber",@"Lime",@"Onyx"];
    NSString* current=app.alternateIconName?:names.firstObject;
    NSMutableArray<NSDictionary*>* rows=[NSMutableArray array];
    __weak CaraSettingsController* owner=self;
    for (NSUInteger i=0;i<names.count;++i) {
        NSString* name=names[i];
        NSString* alternate=i==0?nil:name;
        BOOL selected=[current isEqualToString:name];
        NSMutableDictionary* row=[@{@"title":titles[i],@"symbol":@"app",
                                     @"imageName":[name stringByAppendingString:@"Preview"],
                                     @"selected":@(selected),@"keepOpen":@YES} mutableCopy];
        if (!selected && !updatingAppIcon)
            row[@"action"]=[^{ [owner changeAppIcon:alternate]; } copy];
        [rows addObject:row];
    }
    return rows;
}
- (void)updateVisibleSections {
    if(self.sectionsProvider) self.sections=self.sectionsProvider();
    if(!self.categorized) { visibleSections=self.sections; return; }
    self.title=selectedCategory;
    self.tableView.tableHeaderView=nil;
    for(UIButton* button in sidebar.arrangedSubviews) { UIButtonConfiguration* config=button.configuration; BOOL selected=[button.currentTitle isEqual:selectedCategory]; config.baseForegroundColor=selected?CaraAccent():UIColor.labelColor; config.background.backgroundColor=selected?[CaraAccent() colorWithAlphaComponent:.12]:UIColor.clearColor; button.configuration=config; button.accessibilityTraits=UIAccessibilityTraitButton|(selected?UIAccessibilityTraitSelected:0); }
    if([selectedCategory isEqual:@"Appearance"]) {
        __weak CaraSettingsController* owner=self;
        NSInteger theme=[NSUserDefaults.standardUserDefaults integerForKey:@"libraryTheme"];
        UIView* preview=[[UIView alloc] initWithFrame:CGRectMake(0,0,600,180)];
        UIStackView* cards=[UIStackView new]; cards.axis=UILayoutConstraintAxisHorizontal; cards.distribution=UIStackViewDistributionFillEqually; cards.spacing=12; cards.frame=CGRectMake(20,10,560,150); cards.autoresizingMask=UIViewAutoresizingFlexibleWidth; [preview addSubview:cards];
        for(NSInteger i=0;i<3;++i) { NSInteger chosen=i; UIButton* card=[UIButton buttonWithType:UIButtonTypeSystem]; UIButtonConfiguration* config=[UIButtonConfiguration borderedButtonConfiguration]; config.title=@[@"System",@"Light",@"Dark"][i]; config.image=CaraThemePreview(i); config.imagePlacement=NSDirectionalRectEdgeTop; config.imagePadding=12; config.background.strokeColor=theme==i?CaraAccent():UIColor.separatorColor; config.background.strokeWidth=theme==i?2:1; config.baseForegroundColor=UIColor.labelColor; card.configuration=config; card.accessibilityTraits=UIAccessibilityTraitButton|(theme==i?UIAccessibilityTraitSelected:0); [card addAction:[UIAction actionWithHandler:^(UIAction* a) { [NSUserDefaults.standardUserDefaults setInteger:chosen forKey:@"libraryTheme"]; CaraMenuSound(@"select"); owner.navigationController.overrideUserInterfaceStyle=chosen==1?UIUserInterfaceStyleLight:chosen==2?UIUserInterfaceStyleDark:UIUserInterfaceStyleUnspecified; [owner refresh]; }] forControlEvents:UIControlEventTouchUpInside]; [cards addArrangedSubview:card]; }
        self.tableView.tableHeaderView=preview;
        NSMutableArray* accents=[NSMutableArray new]; for(NSInteger i=0;i<5;++i) { NSInteger value=i; [accents addObject:@{@"title":@[@"Teal",@"Blue",@"Rose",@"Purple",@"Graphite"][i],@"tint":@[[UIColor colorWithRed:0 green:.67 blue:.70 alpha:1],UIColor.systemBlueColor,UIColor.systemPinkColor,UIColor.systemPurpleColor,UIColor.systemGrayColor][i],@"symbol":[NSUserDefaults.standardUserDefaults integerForKey:@"libraryAccent"]==i?@"checkmark.circle.fill":@"circle.fill",@"keepOpen":@YES,@"action":^{ CaraMenuSound(@"select"); [NSUserDefaults.standardUserDefaults setInteger:value forKey:@"libraryAccent"]; owner.view.tintColor=CaraAccent(); owner.navigationController.view.tintColor=CaraAccent(); [owner refresh]; }}]; }
        NSMutableArray* statusRows=[NSMutableArray array];
        for (NSArray<NSString*>* item in @[
            @[@"Status light", @"lightbulb", @"hideStatusLight"],
            @[@"Clock", @"clock", @"hideGameClock"],
            @[@"Battery icon", @"battery.75percent", @"hideBatteryIcon"],
            @[@"Battery percentage", @"percent", @"hideBatteryPercent"]]) {
            NSString* key=item[2];
            [statusRows addObject:@{@"title":item[0], @"symbol":item[1],
                @"value":@(![NSUserDefaults.standardUserDefaults boolForKey:key]),
                @"change":^(BOOL on) {
                    [NSUserDefaults.standardUserDefaults setBool:!on forKey:key];
                    [owner.view.window.rootViewController.view setNeedsLayout];
                }}];
        }
        NSArray<NSDictionary*>* appearanceSections=@[@{@"title":@"In-game status", @"rows":statusRows},@{@"title":@"Accent color",@"rows":accents},@{@"title":@"Collection",@"rows":@[@{@"title":@"Menu sounds",@"symbol":@"speaker.wave.2",@"value":@([NSUserDefaults.standardUserDefaults boolForKey:@"libraryMenuSounds"]),@"change":^(BOOL on) { [NSUserDefaults.standardUserDefaults setBool:on forKey:@"libraryMenuSounds"]; }},@{@"title":@"Show game titles",@"value":@(![NSUserDefaults.standardUserDefaults boolForKey:@"libraryHideTitles"]),@"change":^(BOOL on) { [NSUserDefaults.standardUserDefaults setBool:!on forKey:@"libraryHideTitles"]; }}],@"footer":@"Make your collection feel like home."}];
        NSArray<NSDictionary*>* iconRows=[self appIconRows];
        visibleSections=iconRows.count?[@[@{@"title":@"App icon",@"rows":iconRows}]
            arrayByAddingObjectsFromArray:appearanceSections]:appearanceSections;
        return;
    }
    if ([selectedCategory isEqual:@"About Cara"]) {
        visibleSections = @[@{
            @"title": @"Cara",
            @"rows": @[
                @{@"title": @"Nintendo 3DS emulation",
                  @"subtitle": @"Cara is built on the open-source Citra emulator. See the bundled source and license notices.",
                  @"symbol": @"info.circle"},
                @{@"title": @"Version",
                  @"subtitle": [NSBundle.mainBundle objectForInfoDictionaryKey:@"CFBundleShortVersionString"] ?: @"Development build",
                  @"symbol": @"app"},
                @{@"title": @"Contributors", @"subtitle": @"Derek Anderson", @"symbol": @"person.2"},
                @{@"title": @"Privacy Policy",
                  @"symbol": @"hand.raised",
                  @"action": ^{
                      NSURL* url = [NSURL URLWithString:@"https://dmikey.github.io/cara/privacy.html"];
                      [UIApplication.sharedApplication openURL:url options:@{} completionHandler:nil];
                  }}
            ]
        }];
        return;
    }
    visibleSections=[self.sections filteredArrayUsingPredicate:[NSPredicate predicateWithBlock:^BOOL(NSDictionary* section,NSDictionary* b) { NSString* title=section[@"title"]; if([self->selectedCategory isEqual:@"General"]) return [title isEqual:@"Current game"] || [title isEqual:@"General"] || [title isEqual:@"Recording"]; if ([self->selectedCategory isEqual:@"Display"])
        return [title isEqual:@"Display"] || [title isEqual:@"Cara Motion"];
    if([self->selectedCategory isEqual:@"Advanced"]) return [@[@"Cara Motion",@"Play mode",@"Emulation",@"Rendering",@"Shader options",@"Audio"] containsObject:title]; if([self->selectedCategory isEqual:@"Controls"]) {
        return [title hasSuffix:@"skin"] || [title isEqual:@"Controllers"];
    } if([self->selectedCategory isEqual:@"Library & storage"]) return [title isEqual:@"Game library"] || [title isEqual:@"3DS activity"] || [title isEqual:@"iCloud & Files"]; return [title isEqual:self->selectedCategory]; }]];
    if(!visibleSections.count) visibleSections=@[@{@"title":selectedCategory,@"rows":@[@{@"title":@"Ready to play",@"subtitle":@"Use Emulation to choose a play mode, or Library & storage to add your games.",@"symbol":@"checkmark.circle"}]}];
}
- (void)refresh {
    if (!self.isViewLoaded) {
        [self updateVisibleSections];
        return;
    }

    // UIKit can lay out the old index paths while collecting visible cells.
    // Keep their data source in place until the new sections are ready to reload.
    NSMutableArray<UIView*>* views = [self.tableView.visibleCells mutableCopy];
    while (views.count) {
        UIView* view = views.lastObject;
        [views removeLastObject];
        if ([view isKindOfClass:UISlider.class] && ((UISlider*)view).tracking)
            return;
        [views addObjectsFromArray:view.subviews];
    }

    [self updateVisibleSections];
    [self.tableView reloadData];
}
- (void)done { CaraMenuSound(@"back"); completed=YES; [self dismissViewControllerAnimated:YES completion:^{ if (self.finished) self.finished(); }]; }
- (void)presentationControllerDidDismiss:(UIPresentationController*)controller { if (!completed && self.finished) self.finished(); completed=YES; }
- (NSInteger)numberOfSectionsInTableView:(UITableView*)table { return visibleSections.count; }
- (NSInteger)tableView:(UITableView*)table numberOfRowsInSection:(NSInteger)section { return [visibleSections[section][@"rows"] count]; }
- (NSString*)tableView:(UITableView*)table titleForHeaderInSection:(NSInteger)section { return visibleSections[section][@"title"]; }
- (NSString*)tableView:(UITableView*)table titleForFooterInSection:(NSInteger)section { return visibleSections[section][@"footer"]; }
- (UITableViewCell*)tableView:(UITableView*)table cellForRowAtIndexPath:(NSIndexPath*)path {
    NSDictionary* row=visibleSections[path.section][@"rows"][path.row];
    if (row[@"gameHeader"]) return CaraGameHeader(row);
    if (row[@"slider"]) { CaraSliderCell* cell=[[CaraSliderCell alloc] initWithStyle:UITableViewCellStyleDefault reuseIdentifier:nil]; [cell configure:row enabled:!row[@"enabled"] || [row[@"enabled"] boolValue] tint:(self.categorized || self.usesLibraryAppearance)?CaraAccent():CaraOrange()]; return cell; }
    UITableViewCell* cell=[[UITableViewCell alloc] initWithStyle:UITableViewCellStyleSubtitle reuseIdentifier:nil];
    cell.textLabel.text=row[@"title"]; cell.textLabel.font=[UIFont preferredFontForTextStyle:UIFontTextStyleBody]; cell.textLabel.adjustsFontForContentSizeCategory=YES; cell.textLabel.numberOfLines=0;
    cell.detailTextLabel.text=row[@"subtitle"]; cell.detailTextLabel.font=[UIFont preferredFontForTextStyle:UIFontTextStyleCaption1]; cell.detailTextLabel.adjustsFontForContentSizeCategory=YES; cell.detailTextLabel.numberOfLines=0;
    if (row[@"gameStatus"] || [row[@"sound"] isEqual:@"launch"]) {
        cell.textLabel.font=[UIFont preferredFontForTextStyle:UIFontTextStyleHeadline];
        cell.detailTextLabel.font=[UIFont preferredFontForTextStyle:UIFontTextStyleSubheadline];
    }
    UIImage* preview=row[@"preview"] ?: (row[@"imageName"]?[UIImage imageNamed:row[@"imageName"]]:nil);
    cell.imageView.image=preview?:[UIImage systemImageNamed:row[@"symbol"]?:@"circle"];
    if (preview) {
        cell.imageView.layer.cornerRadius=10;
        cell.imageView.clipsToBounds=YES;
    }
    cell.imageView.tintColor=row[@"tint"]?:([row[@"destructive"] boolValue]?UIColor.systemRedColor:((self.categorized || self.usesLibraryAppearance)?CaraAccent():CaraOrange()));
    BOOL enabled=!row[@"enabled"] || [row[@"enabled"] boolValue];
    cell.textLabel.textColor=!enabled?UIColor.tertiaryLabelColor:([row[@"destructive"] boolValue]?UIColor.systemRedColor:UIColor.labelColor);
    cell.selectionStyle=row[@"action"] && enabled?UITableViewCellSelectionStyleDefault:UITableViewCellSelectionStyleNone;
    cell.userInteractionEnabled=enabled;
    if (row[@"options"]) {
        NSArray<NSString*>* labels = row[@"options"];
        NSUInteger selected = [row[@"choice"] unsignedIntegerValue];
        if (selected >= labels.count) selected = 0;
        void (^choose)(NSUInteger) = row[@"choose"];
        NSMutableArray* actions = [NSMutableArray array];
        for (NSUInteger i = 0; i < labels.count; ++i) {
            UIAction* option = [UIAction actionWithTitle:labels[i] image:nil identifier:nil
                handler:^(UIAction* sender) {
                    CaraMenuSound(@"select");
                    choose(i);
                }];
            option.state = i == selected ? UIMenuElementStateOn : UIMenuElementStateOff;
            [actions addObject:option];
        }
        UIButtonConfiguration* style = [UIButtonConfiguration plainButtonConfiguration];
        style.title = labels[selected];
        style.image = [UIImage systemImageNamed:@"chevron.up.chevron.down"];
        style.imagePlacement = NSDirectionalRectEdgeTrailing;
        style.imagePadding = 6;
        style.contentInsets = NSDirectionalEdgeInsetsMake(0, 4, 0, 0);
        UIButton* button = [UIButton buttonWithConfiguration:style primaryAction:nil];
        button.menu = [UIMenu menuWithTitle:row[@"title"] children:actions];
        button.showsMenuAsPrimaryAction = YES;
        button.tintColor = cell.imageView.tintColor;
        button.accessibilityLabel = row[@"title"];
        button.accessibilityValue = labels[selected];
        [button sizeToFit];
        CGRect bounds = button.bounds;
        bounds.size.height = MAX(44, bounds.size.height);
        button.bounds = bounds;
        cell.accessoryView = button;
        cell.selectionStyle = UITableViewCellSelectionStyleDefault;
    } else if (row[@"value"]) {
        __weak CaraSettingsController* weakSettings=self;
        UISwitch* toggle=[UISwitch new]; toggle.onTintColor=(self.categorized || self.usesLibraryAppearance)?CaraAccent():CaraOrange(); toggle.on=[row[@"value"] boolValue]; toggle.enabled=enabled; toggle.accessibilityLabel=row[@"title"];
        __weak UISwitch* weakToggle=toggle;
        [toggle addAction:[UIAction actionWithHandler:^(UIAction* action) { void(^change)(BOOL)=row[@"change"]; if (change) change(weakToggle.on); CaraMenuSound(@"toggle"); [weakSettings refresh]; }] forControlEvents:UIControlEventValueChanged]; cell.accessoryView=toggle;
    } else if ([row[@"selected"] boolValue]) {
        cell.accessoryType=UITableViewCellAccessoryCheckmark;
        cell.accessibilityTraits|=UIAccessibilityTraitSelected;
    } else if (row[@"action"] && enabled && !row[@"imageName"]) {
        cell.accessoryType=UITableViewCellAccessoryDisclosureIndicator;
    }
    return cell;
}
- (void)tableView:(UITableView*)table didSelectRowAtIndexPath:(NSIndexPath*)path {
    [table deselectRowAtIndexPath:path animated:YES]; NSDictionary* row=visibleSections[path.section][@"rows"][path.row];
    if (row[@"options"]) {
        UIButton* button = (UIButton*)[table cellForRowAtIndexPath:path].accessoryView;
        [button performPrimaryAction];
        return;
    }
    void(^action)(void)=row[@"action"]; if (!action || (row[@"enabled"] && ![row[@"enabled"] boolValue])) return;
    CaraMenuSound(row[@"sound"]?:@"select");
    if([row[@"keepOpen"] boolValue]) { action(); return; }
    completed=YES; [self dismissViewControllerAnimated:YES completion:action];
}
@end

@implementation CaraStatsView {
    UIStackView* bar;
    NSArray<UILabel*>* values;
    NSArray<UILabel*>* labels;
}
- (instancetype)initWithFrame:(CGRect)frame {
    if ((self=[super initWithFrame:frame])) {
        self.backgroundColor=[UIColor colorWithRed:.025 green:.035 blue:.025 alpha:1]; self.layer.cornerRadius=12;
        self.layer.borderWidth=.5; self.layer.borderColor=[UIColor colorWithRed:.23 green:.29 blue:.20 alpha:1].CGColor;
        self.userInteractionEnabled=NO; self.isAccessibilityElement=YES;
        NSMutableArray* columns=[NSMutableArray new],*numbers=[NSMutableArray new],*captions=[NSMutableArray new];
        for (NSString* name in @[@"FPS",@"SPEED",@"GUEST CPU"]) {
            UILabel* value=[UILabel new]; value.text=@"—"; value.textColor=[UIColor colorWithRed:.90 green:.87 blue:.78 alpha:1]; value.textAlignment=NSTextAlignmentCenter; value.adjustsFontSizeToFitWidth=YES; value.minimumScaleFactor=.65;
            UILabel* label=[UILabel new]; label.text=name; label.textColor=[UIColor colorWithRed:.59 green:.64 blue:.51 alpha:1]; label.textAlignment=NSTextAlignmentCenter;
            UIStackView* column=[[UIStackView alloc] initWithArrangedSubviews:@[value,label]]; column.axis=UILayoutConstraintAxisVertical; column.spacing=1;
            [columns addObject:column]; [numbers addObject:value]; [captions addObject:label];
        }
        values=numbers; labels=captions;
        bar=[[UIStackView alloc] initWithArrangedSubviews:columns]; bar.distribution=UIStackViewDistributionFillEqually; bar.alignment=UIStackViewAlignmentCenter;
        [self addSubview:bar];
    } return self;
}
- (void)layoutSubviews {
    [super layoutSubviews];
    bar.frame=CGRectInset(self.bounds,4,2);
    CGFloat numberSize=self.bounds.size.height<38?13:17;
    for (UILabel* value in values) value.font=[UIFont monospacedDigitSystemFontOfSize:numberSize weight:UIFontWeightSemibold];
    for (UILabel* label in labels) label.font=[UIFont systemFontOfSize:self.bounds.size.height<38?7:8.5 weight:UIFontWeightSemibold];
}
- (void)updateGameFPS:(double)fps speed:(double)speed guestClock:(unsigned)clock adaptive:(BOOL)adaptive {
    values[0].text=std::isfinite(fps) && fps>=0?[NSString stringWithFormat:@"%.0f",fps]:@"—";
    values[1].text=[NSString stringWithFormat:@"%.0f%%",speed];
    values[2].text=[NSString stringWithFormat:@"%u%%",clock];
    labels[2].text=adaptive?@"CPU AUTO":@"GUEST CPU";
    values[1].textColor=speed<95?CaraOrange():[UIColor colorWithRed:.75 green:.83 blue:.63 alpha:1];
    self.accessibilityLabel=[NSString stringWithFormat:@"%@ game frames per second, %.0f percent speed, guest CPU %u percent%@",values[0].text,speed,clock,adaptive?@", adaptive":@""];
}
#ifdef CARA_PRIVATE_MOTION
- (void)setMotionCaption:(NSString*)caption {
    labels[0].adjustsFontSizeToFitWidth=YES;
    labels[0].minimumScaleFactor=.65;
    labels[0].text=caption ?: @"FPS";
    if (caption) self.accessibilityLabel=[self.accessibilityLabel stringByAppendingFormat:@", %@",caption];
}
#endif
- (void)showInactiveGuestClock:(unsigned)clock adaptive:(BOOL)adaptive {
#ifdef CARA_PRIVATE_MOTION
    labels[0].text=@"FPS";
#endif
    values[0].text=@"—"; values[1].text=@"—";
    values[2].text=adaptive?@"AUTO":[NSString stringWithFormat:@"%u%%",clock];
    labels[2].text=@"GUEST CPU";
    values[1].textColor=UIColor.secondaryLabelColor;
    self.accessibilityLabel=adaptive?@"No live game metrics, adaptive guest CPU":
        [NSString stringWithFormat:@"No live game metrics, configured guest CPU %u percent",clock];
}
@end

@implementation CaraDeviceStatusView {
    UILabel* clockLabel;
    UILabel* batteryLabel;
    UIImageView* batteryIcon;
    UIStackView* bar;
    NSDateFormatter* clockFormatter;
    NSTimer* minuteTimer;
    BOOL enabledBatteryMonitoring;
    BOOL showClock, showIcon, showPercent;
}
- (instancetype)initWithFrame:(CGRect)frame {
    if ((self=[super initWithFrame:frame])) {
        self.backgroundColor=[UIColor colorWithRed:.025 green:.035 blue:.025 alpha:1];
        self.layer.cornerRadius=12;
        self.layer.borderWidth=.5;
        self.layer.borderColor=[UIColor colorWithRed:.23 green:.29 blue:.20 alpha:.78].CGColor;
        self.userInteractionEnabled=NO;
        self.isAccessibilityElement=YES;
        self.accessibilityIdentifier=@"device-status-hud";
        clockLabel=[UILabel new];
        batteryLabel=[UILabel new];
        for (UILabel* label in @[clockLabel,batteryLabel]) {
            label.font=[UIFont monospacedDigitSystemFontOfSize:12 weight:UIFontWeightMedium];
            label.textColor=[UIColor colorWithRed:.77 green:.79 blue:.70 alpha:1];
            label.adjustsFontSizeToFitWidth=YES;
            label.minimumScaleFactor=.75;
        }
        batteryLabel.textAlignment=NSTextAlignmentRight;
        batteryIcon=[UIImageView new];
        batteryIcon.contentMode=UIViewContentModeScaleAspectFit;
        batteryIcon.tintColor=batteryLabel.textColor;
        NSLayoutConstraint* iconWidth=[batteryIcon.widthAnchor constraintEqualToConstant:22];
        iconWidth.priority=UILayoutPriorityRequired-1;
        iconWidth.active=YES;
        bar=[[UIStackView alloc] initWithArrangedSubviews:@[clockLabel,batteryIcon,batteryLabel]];
        bar.spacing=8;
        bar.alignment=UIStackViewAlignmentCenter;
        [self addSubview:bar];
        [self reloadPreferences];
    }
    return self;
}
- (void)reloadPreferences {
    NSUserDefaults* prefs=NSUserDefaults.standardUserDefaults;
    BOOL clock=![prefs boolForKey:@"hideGameClock"];
    BOOL icon=![prefs boolForKey:@"hideBatteryIcon"];
    BOOL percent=![prefs boolForKey:@"hideBatteryPercent"];
    if (clock==showClock && icon==showIcon && percent==showPercent) return;
    self.monitoring=NO;
    showClock=clock;
    showIcon=icon;
    showPercent=percent;
}
- (CGFloat)preferredWidth {
    const NSInteger count=showClock+showIcon+showPercent;
    if (!count) return 0;
    return 18+8*(count-1)+(showClock?62:0)+(showIcon?22:0)+(showPercent?36:0);
}
- (void)layoutSubviews {
    [super layoutSubviews];
    const CGSize fit=[bar systemLayoutSizeFittingSize:UILayoutFittingCompressedSize];
    const CGFloat width=MIN(fit.width,MAX(0,CGRectGetWidth(self.bounds)-18));
    bar.frame=CGRectMake((CGRectGetWidth(self.bounds)-width)/2,0,width,CGRectGetHeight(self.bounds));
}
- (void)updateStatus {
    NSString* time=[clockFormatter stringFromDate:NSDate.date];
    clockLabel.hidden=!showClock;
    clockLabel.text=time;
    UIDevice* device=UIDevice.currentDevice;
    const float level=device.batteryLevel;
    NSString* battery=level>=0 && level<=1
        ? [NSString localizedStringWithFormat:@"%.0f%%",double(level)*100] : nil;
    NSString* symbol=device.batteryState==UIDeviceBatteryStateCharging ? @"battery.100percent.bolt" :
        level<.125 ? @"battery.0percent" : level<.375 ? @"battery.25percent" :
        level<.625 ? @"battery.50percent" : level<.875 ? @"battery.75percent" : @"battery.100percent";
    batteryIcon.image=[UIImage systemImageNamed:symbol];
    batteryIcon.hidden=!showIcon || !battery;
    batteryLabel.hidden=!showPercent || !battery;
    self.alpha=(showClock || ((showIcon || showPercent) && battery))?1:0;
    batteryLabel.text=battery;
    [self setNeedsLayout];
    NSString* power=device.batteryState==UIDeviceBatteryStateCharging?@", charging":@"";
    NSMutableArray* parts=[NSMutableArray array];
    if (showClock && time) [parts addObject:time];
    if ((showIcon || showPercent) && battery)
        [parts addObject:[NSString stringWithFormat:@"Battery %@%@",battery,power]];
    self.accessibilityLabel=[parts componentsJoinedByString:@", "];
}
- (void)resetClock {
    [minuteTimer invalidate];
    clockFormatter=[NSDateFormatter new];
    clockFormatter.dateStyle=NSDateFormatterNoStyle;
    clockFormatter.timeStyle=NSDateFormatterShortStyle;
    [self updateStatus];
    const NSTimeInterval seconds=NSDate.date.timeIntervalSince1970;
    const NSTimeInterval untilNextMinute=60-std::fmod(seconds,60);
    __weak CaraDeviceStatusView* weakSelf=self;
    minuteTimer=[[NSTimer alloc] initWithFireDate:[NSDate dateWithTimeIntervalSinceNow:untilNextMinute]
        interval:60 repeats:YES block:^(NSTimer* timer) { [weakSelf updateStatus]; }];
    minuteTimer.tolerance=.5;
    [NSRunLoop.mainRunLoop addTimer:minuteTimer forMode:NSRunLoopCommonModes];
}
- (void)batteryChanged:(NSNotification*)note { [self updateStatus]; }
- (void)clockChanged:(NSNotification*)note { [self resetClock]; }
- (void)setMonitoring:(BOOL)monitoring {
    if (_monitoring==monitoring) return;
    _monitoring=monitoring;
    NSNotificationCenter* center=NSNotificationCenter.defaultCenter;
    UIDevice* device=UIDevice.currentDevice;
    if (monitoring) {
        if (showIcon || showPercent) {
            enabledBatteryMonitoring=!device.batteryMonitoringEnabled;
            device.batteryMonitoringEnabled=YES;
            for (NSNotificationName event in @[UIDeviceBatteryLevelDidChangeNotification,
                                               UIDeviceBatteryStateDidChangeNotification])
                [center addObserver:self selector:@selector(batteryChanged:) name:event object:device];
        }
        if (!showClock) {
            [self updateStatus];
            return;
        }
        for (NSNotificationName event in @[UIApplicationSignificantTimeChangeNotification,
                                          NSCurrentLocaleDidChangeNotification,
                                          NSSystemTimeZoneDidChangeNotification])
            [center addObserver:self selector:@selector(clockChanged:) name:event object:nil];
        [self resetClock];
    } else {
        [center removeObserver:self];
        [minuteTimer invalidate];
        minuteTimer=nil;
        if (enabledBatteryMonitoring) device.batteryMonitoringEnabled=NO;
        enabledBatteryMonitoring=NO;
    }
}
- (void)dealloc { self.monitoring=NO; }
@end

@implementation CaraSessionIndicator {
    CALayer* socket;
    CALayer* light;
}
- (instancetype)initWithFrame:(CGRect)frame {
    if ((self=[super initWithFrame:frame])) {
        self.userInteractionEnabled=NO; self.isAccessibilityElement=YES;
        self.accessibilityIdentifier=@"game-status-light"; self.accessibilityLabel=@"Game status";
        socket=[CALayer layer]; socket.backgroundColor=[UIColor colorWithWhite:.035 alpha:1].CGColor;
        socket.borderWidth=1; socket.borderColor=[UIColor colorWithWhite:.24 alpha:1].CGColor;
        light=[CALayer layer]; light.shadowOffset=CGSizeZero; light.shadowRadius=5;
        [self.layer addSublayer:socket]; [self.layer addSublayer:light];
        [self updateLight:CaraStatusLightDim accessibilityStatus:@"Stopped"];
    } return self;
}
- (void)layoutSubviews {
    [super layoutSubviews];
    const CGFloat diameter=MAX(4,MIN(18,MIN(self.bounds.size.width,self.bounds.size.height)-2));
    socket.frame=CGRectMake(CGRectGetMidX(self.bounds)-diameter/2,CGRectGetMidY(self.bounds)-diameter/2,diameter,diameter); socket.cornerRadius=diameter/2;
    light.frame=CGRectInset(socket.frame,diameter*2/9,diameter*2/9); light.cornerRadius=light.bounds.size.width/2;
    light.shadowPath=[UIBezierPath bezierPathWithOvalInRect:light.bounds].CGPath;
}
- (void)updateLight:(CaraStatusLight)state accessibilityStatus:(NSString*)status {
    UIColor* color=state==CaraStatusLightGreen?[UIColor colorWithRed:.43 green:.82 blue:.36 alpha:1]:
        state==CaraStatusLightAmber?[UIColor colorWithRed:1 green:.67 blue:.23 alpha:1]:
        state==CaraStatusLightRed?[UIColor colorWithRed:1 green:.28 blue:.23 alpha:1]:
        [UIColor colorWithRed:.25 green:.29 blue:.23 alpha:1];
    [CATransaction begin]; [CATransaction setDisableActions:YES];
    light.backgroundColor=color.CGColor; light.shadowColor=color.CGColor;
    light.shadowOpacity=state==CaraStatusLightDim?0:.55;
    [CATransaction commit]; self.accessibilityValue=status;
}
@end

#include "ios/menu_navigation.inc"
