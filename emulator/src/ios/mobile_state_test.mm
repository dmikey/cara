// SPDX-License-Identifier: GPL-2.0-or-later
// Separate QA app. Only opens the bundled counter and its own disposable run directory.
#import <UIKit/UIKit.h>
#include <cstdlib>
#include <string>

int CaraMobileStateTest(int argc, char** argv);

@interface CounterSceneDelegate : UIResponder <UIWindowSceneDelegate>
@property(nonatomic, strong) UIWindow* window;
@end

@implementation CounterSceneDelegate
- (void)scene:(UIScene*)scene willConnectToSession:(UISceneSession*)session
      options:(UISceneConnectionOptions*)options {
    self.window = [[UIWindow alloc] initWithWindowScene:(UIWindowScene*)scene];
    UIViewController* controller = [UIViewController new];
    UILabel* label = [[UILabel alloc] initWithFrame:self.window.bounds];
    label.textAlignment = NSTextAlignmentCenter;
    label.backgroundColor = UIColor.systemBackgroundColor;
    label.text = @"Waiting for a test run";
    controller.view = label;
    self.window.rootViewController = controller;
    [self.window makeKeyAndVisible];
    NSString* run = NSProcessInfo.processInfo.environment[@"CARA_STATE_RUN"];
    if (!run.length || run.length > 32 ||
        [run rangeOfCharacterFromSet:NSCharacterSet.alphanumericCharacterSet.invertedSet].location != NSNotFound)
        return;
    NSString* root = [NSSearchPathForDirectoriesInDomains(NSDocumentDirectory, NSUserDomainMask, YES) firstObject];
    NSString* path = [root stringByAppendingPathComponent:run];
    NSString* elf = [NSBundle.mainBundle pathForResource:@"counter" ofType:@"elf"];
    if (!elf || [NSFileManager.defaultManager fileExistsAtPath:[path stringByAppendingPathComponent:@"userdata"]]) {
        label.text = @"Missing fixture or reused test directory";
        return;
    }
    label.text = @"Running counter";
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
        @autoreleasepool {
            setenv("CARA_TEST_TRANSFER", "1", 1);
            std::string name = "counter", source = elf.fileSystemRepresentation, output = path.fileSystemRepresentation;
            char* args[] = {name.data(), source.data(), output.data(), nullptr};
            int result = CaraMobileStateTest(3, args);
            NSString* status = result ? @"FAIL" : @"PASS";
            [status writeToFile:[path stringByAppendingPathComponent:@"result.txt"]
                     atomically:YES encoding:NSUTF8StringEncoding error:nil];
            dispatch_async(dispatch_get_main_queue(), ^{ label.text = status; });
        }
    });
}
@end

@interface CounterDelegate : UIResponder <UIApplicationDelegate>
@end
@implementation CounterDelegate
@end

int main(int argc, char** argv) {
    @autoreleasepool {
        return UIApplicationMain(argc, argv, nil, NSStringFromClass(CounterDelegate.class));
    }
}
