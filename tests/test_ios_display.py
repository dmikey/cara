"""Check private Motion routing and exercise the shared iOS picker blocks on macOS."""
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
SRC = ROOT / 'emulator/src'
MAIN = (SRC / 'ios/main.mm').read_text()
SHELL = (SRC / 'ios/shell_controllers.mm').read_text()


class DisplayTests(unittest.TestCase):
    def test_global_and_game_settings_share_pickers(self):
        self.assertIn('CaraDisplayPickers(display, CaraResolution(nil,', MAIN)
        self.assertIn('CaraDisplayPickers(display, CaraResolution(values,', MAIN)
        self.assertIn('button.showsMenuAsPrimaryAction = YES', SHELL)
        self.assertIn('[button performPrimaryAction]', SHELL)

    def test_motion_visibility_is_separate_from_session_eligibility(self):
        preferences = MAIN[MAIN.index('- (NSArray*)settingsSections {'):MAIN.index('- (void)showFullSettings {')]
        self.assertIn('@"title":@"Cara Motion"', preferences)
        self.assertNotIn('maximumFramesPerSecond>=120', preferences)
        self.assertIn('CaraMotionRequested() && self.view.window.screen.maximumFramesPerSecond>=120', MAIN)
        for name in ['Display', 'Advanced']:
            route = SHELL.split('selectedCategory isEqual:@"' + name + '"]', 1)[1].split(';', 1)[0]
            self.assertIn('@"Cara Motion"', route)

    def test_motion_preserves_settings(self):
        self.assertNotIn('CaraMotionSession ? 1', MAIN)
        self.assertNotIn('presentationScale==1 &&', MAIN)
        self.assertIn('scale:presentation_scale upscale:upscale', MAIN)
        self.assertIn('CaraResolution(CaraGameOverrides,', MAIN)
        for key in ('gameTextureFilter', 'gameTextureAnisotropy', 'losslessScreenScale'):
            self.assertIn('CaraEmulationValue(@"' + key + '")', MAIN)

    @unittest.skipUnless(sys.platform == 'darwin', 'requires Apple Foundation')
    def test_picker_callbacks_after_construction(self):
        helpers = MAIN[MAIN.index('static NSInteger CaraGLESAnisotropyPreset('):]
        helpers = helpers[:helpers.index('#endif')]
        program = r'''
#import <Foundation/Foundation.h>
#include <algorithm>
#include <cassert>
#include "cara/display_scaling.h"
#include "ios/game_resolution.h"
static NSInteger limit;
static NSInteger CaraGLESAnisotropyLimit() { return limit; }
''' + helpers + r'''
// UIKit invokes the action long after the settings provider returns.
__attribute__((noinline)) static void buildRows(NSMutableArray* rows, NSMutableDictionary* settings) {
    NSDictionary* game = @{@"internalResolution":@"4"};
    CaraDisplayPickers(rows, CaraResolution(game, nil),
        ^id(NSString* key) { return settings[key]; },
        ^(NSString* key, NSNumber* value) { settings[key] = value; });
}
__attribute__((noinline)) static void overwriteStack() {
    volatile unsigned char bytes[16384];
    for (unsigned i=0;i<sizeof(bytes);++i) bytes[i]=0;
}
int main() {
    @autoreleasepool {
        for (NSInteger cap : {1,2,4,8,16}) {
            limit = cap;
            NSMutableArray* rows = [NSMutableArray array];
            NSMutableDictionary* settings = [@{@"gameTextureFilter":@1,
                @"gameTextureAnisotropy":@8, @"losslessScreenScale":@2} mutableCopy];
            @autoreleasepool { buildRows(rows, settings); }
            overwriteStack();
            assert(rows.count == (cap == 1 ? 3 : 4));
            auto check = [&](NSUInteger row, NSString* key, NSUInteger chosen, NSArray* values) {
                NSDictionary* item = rows[row];
                assert([item[@"choice"] unsignedIntegerValue] == chosen);
                assert([item[@"options"] count] == values.count);
                void (^choose)(NSUInteger) = item[@"choose"];
                for (NSUInteger i = 0; i < values.count; ++i) {
                    choose(i);
                    assert([settings[key] isEqual:values[i]]);
                }
            };
            check(0, @"internalResolution", 3, @[@1,@2,@3,@4]);
            check(1, @"gameTextureFilter", 1, @[@0,@1,@2]);
            if (cap > 1) {
                NSUInteger top = cap >= 8 ? 3 : cap >= 4 ? 2 : 1;
                check(2, @"gameTextureAnisotropy", top,
                      [@[@1,@2,@4,@8] subarrayWithRange:NSMakeRange(0,top+1)]);
            }
            check(rows.count - 1, @"losslessScreenScale", 1, @[@0,@2,@4]);
            if (cap == 8) {
                auto choose = [&](NSUInteger row, NSUInteger index) {
                    void (^select)(NSUInteger) = rows[row][@"choose"];
                    select(index);
                };
                NSArray* toggles = @[@"lcd_color", @"smooth_edges", @"stereo_sbs", @"caraMotionEnabled"];
                for (unsigned mask = 0; mask < 16; ++mask) {
                    NSMutableDictionary* expected = [NSMutableDictionary dictionary];
                    for (unsigned bit = 0; bit < 4; ++bit)
                        expected[toggles[bit]] = @((mask >> bit) & 1);
                    [settings addEntriesFromDictionary:expected];
                    for (unsigned r = 0; r < 4; ++r)
                        for (unsigned f = 0; f < 3; ++f)
                            for (unsigned a = 0; a < 4; ++a)
                                for (unsigned scale = 0; scale < 3; ++scale) {
                                    choose(0, r);
                                    choose(1, f);
                                    choose(2, a);
                                    choose(3, scale);
                                    assert(CaraResolution(settings, nil) == r + 1);
                                    assert([settings[@"gameTextureFilter"] isEqual:@(f)]);
                                    assert([settings[@"gameTextureAnisotropy"] isEqual:@(1u << a)]);
                                    assert([settings[@"losslessScreenScale"] isEqual:@(scale * 2)]);
                                    for (NSString* key in toggles)
                                        assert([settings[key] isEqual:expected[key]]);
                                }
                }
            }
        }
    }
}
'''
        with tempfile.TemporaryDirectory() as folder:
            binary = Path(folder) / 'display'
            subprocess.run(['xcrun', 'clang++', '-std=c++20', '-fobjc-arc', '-O2', '-fsanitize=address',
                            '-fsanitize-address-use-after-return=always',
                            '-I', SRC, '-framework', 'Foundation', '-x', 'objective-c++',
                            '-', '-o', binary], input=program, text=True, check=True)
            subprocess.run([binary], check=True)


if __name__ == '__main__':
    unittest.main()
