// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#import <UIKit/UIKit.h>
#import "ios/library_store.h"


@interface CaraLibraryController : UIViewController
@property(strong,nonatomic) CaraLibraryStore* store;
@property(copy,nonatomic) void(^openGame)(NSURL*);
@property(copy,nonatomic) void(^startFresh)(NSURL*);
@property(copy,nonatomic) void(^checkGameFile)(NSURL*, UIViewController*);
@property(copy,nonatomic) void(^onlineRooms)(NSURL*, UINavigationController*);
// State rows contain title, subtitle, compatible, and filename; the engine validates again on load.
@property(copy,nonatomic) NSArray<NSDictionary*>*(^statesForGame)(NSURL*);
@property(copy,nonatomic) void(^startFromState)(NSURL*,NSString*);
@property(copy,nonatomic) void(^gameSettings)(NSURL*);
@property(copy,nonatomic) void(^clearGameSettings)(NSURL*);
@property(copy,nonatomic) NSURL* activeGameURL;
@property(copy,nonatomic) BOOL(^gameFileInUse)(NSURL*);
@property(copy,nonatomic) void(^addGame)(void);
@property(copy,nonatomic) void(^chooseFolder)(void);
@property(copy,nonatomic) void(^showSettings)(void);
@property(copy,nonatomic) void(^resumeGame)(void);
@property(nonatomic) BOOL canResume;
@property(copy,nonatomic) NSString* syncTitle;
@property(copy,nonatomic) NSString* syncDetail;
@property(nonatomic) BOOL syncing;
- (void)reloadLibrary;
- (void)suspendArtwork;
- (NSString*)reportTitleForURL:(NSURL*)url;
@end

@interface CaraSettingsController : UIViewController <UIAdaptivePresentationControllerDelegate,UITableViewDataSource,UITableViewDelegate>
@property(strong,nonatomic) UITableView* tableView;
// Each section has title, footer and rows. Rows use title, subtitle, symbol,
// enabled, optional value/change (switch), and action (dismiss then perform).
@property(nonatomic) BOOL categorized;
@property(nonatomic) BOOL usesLibraryAppearance;
@property(copy,nonatomic) NSArray<NSDictionary*>*(^sectionsProvider)(void);
@property(copy,nonatomic) NSArray<NSDictionary*>* sections;
@property(copy,nonatomic) void(^finished)(void);
- (void)refresh;
@end

@interface CaraStatsView : UIView
- (void)updateGameFPS:(double)fps speed:(double)speed guestClock:(unsigned)clock adaptive:(BOOL)adaptive;
#ifdef CARA_PRIVATE_MOTION
- (void)setMotionCaption:(NSString*)caption;
#endif
- (void)showInactiveGuestClock:(unsigned)clock adaptive:(BOOL)adaptive;
@end

@interface CaraDeviceStatusView : UIView
- (void)reloadPreferences;
@property(nonatomic, readonly) CGFloat preferredWidth;
@property(nonatomic, getter=isMonitoring) BOOL monitoring;
@end

typedef NS_ENUM(NSUInteger,CaraStatusLight) {
    CaraStatusLightDim, CaraStatusLightGreen, CaraStatusLightAmber, CaraStatusLightRed
};
@interface CaraSessionIndicator : UIView
- (void)updateLight:(CaraStatusLight)light accessibilityStatus:(NSString*)status;
@end

@interface CaraMenuNavigation : NSObject
- (void)press:(NSString*)button from:(UIViewController*)root;
- (void)reset;
@end

@interface UIAlertAction (CaraNavigation)
+ (instancetype)cara_actionWithTitle:(NSString*)title style:(UIAlertActionStyle)style handler:(void(^)(UIAlertAction*))handler;
@end
