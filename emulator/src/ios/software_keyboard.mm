// SPDX-License-Identifier: GPL-2.0-or-later
#import "ios/software_keyboard.h"
#import <objc/runtime.h>

#include <string>

@interface CaraKeyboardLengthDelegate : NSObject <UITextFieldDelegate>
@property(nonatomic) NSUInteger maximumLength;
@end

@implementation CaraKeyboardLengthDelegate
- (BOOL)textField:(UITextField*)field shouldChangeCharactersInRange:(NSRange)range
    replacementString:(NSString*)replacement {
    if (range.location > field.text.length || NSMaxRange(range) > field.text.length) return NO;
    NSString* updated = [field.text stringByReplacingCharactersInRange:range withString:replacement];
    // NSString length counts UTF-16 code units, matching the guest applet.
    return updated.length <= self.maximumLength;
}
@end

static char kCaraKeyboardDelegateKey;

namespace Cara::iOS {
namespace {

NSString* ToNSString(const std::string& text) {
    NSString* value = [NSString stringWithUTF8String:text.c_str()];
    return value ?: @"";
}

NSString* ValidationMessage(Frontend::ValidationError error, unsigned maximum) {
    using Frontend::ValidationError;
    switch (error) {
    case ValidationError::FixedLengthRequired:
        return [NSString stringWithFormat:@"Enter exactly %u characters.", maximum];
    case ValidationError::MaxLengthExceeded:
        return [NSString stringWithFormat:@"Use no more than %u characters.", maximum];
    case ValidationError::BlankInputNotAllowed:
        return @"Enter more than spaces.";
    case ValidationError::EmptyInputNotAllowed:
        return @"Enter some text.";
    case ValidationError::MaxDigitsExceeded:
        return @"That has too many numbers.";
    case ValidationError::AtSignNotAllowed:
        return @"The @ symbol is not allowed here.";
    case ValidationError::PercentNotAllowed:
        return @"The % symbol is not allowed here.";
    case ValidationError::BackslashNotAllowed:
        return @"The backslash symbol is not allowed here.";
    default:
        return @"That entry cannot be used here.";
    }
}

class NativeKeyboard final : public Frontend::SoftwareKeyboard,
                             public std::enable_shared_from_this<NativeKeyboard> {
public:
    explicit NativeKeyboard(std::function<void(UIAlertController*)> presenter_)
        : presenter(std::move(presenter_)) {}

    void Execute(const Frontend::KeyboardConfig& request) override {
        SoftwareKeyboard::Execute(request);
        const Frontend::KeyboardConfig requestCopy=request;
        const std::string error = std::move(pending_error);
        pending_error.clear();
        const std::weak_ptr<NativeKeyboard> weak = shared_from_this();
        dispatch_async(dispatch_get_main_queue(), ^{
            if (auto keyboard = weak.lock())
                keyboard->Present(requestCopy, ToNSString(error), @"");
        });
    }

    void ShowError(const std::string& error) override {
        // HLE calls Execute again when its callback requests another entry.
        pending_error = error;
    }

private:
    void Present(const Frontend::KeyboardConfig& request, NSString* error,
                 NSString* initial) {
        const Frontend::KeyboardConfig requestCopy=request;
        const NSUInteger maximumLength=request.max_text_length;
        NSString* hint = ToNSString(request.hint_text);
        NSString* message = error.length ? error : hint;
        UIAlertController* alert = [UIAlertController
            alertControllerWithTitle:@"Enter text"
            message:message.length ? message : nil
            preferredStyle:UIAlertControllerStyleAlert];
        alert.restorationIdentifier=@"CaraGuestKeyboard";
        __weak UIAlertController* weakAlert=alert;
        [alert addTextFieldWithConfigurationHandler:^(UITextField* field) {
            field.placeholder = hint;
            field.text = initial;
            field.autocorrectionType = UITextAutocorrectionTypeNo;
            field.clearButtonMode = UITextFieldViewModeWhileEditing;
            CaraKeyboardLengthDelegate* limit=[CaraKeyboardLengthDelegate new];
            limit.maximumLength=maximumLength;
            field.delegate=limit;
            objc_setAssociatedObject(weakAlert, &kCaraKeyboardDelegateKey, limit,
                                     OBJC_ASSOCIATION_RETAIN_NONATOMIC);
        }];

        const std::weak_ptr<NativeKeyboard> weak = shared_from_this();
        auto add = [&](unsigned button, NSString* fallback, UIAlertActionStyle style) {
            NSString* label = button < request.button_text.size()
                ? ToNSString(request.button_text[button]) : @"";
            if (!label.length) label = fallback;
            [alert addAction:[UIAlertAction actionWithTitle:label style:style
                handler:^(__unused UIAlertAction* action) {
                    auto keyboard = weak.lock();
                    if (!keyboard) return;
                    NSString* submitted = button == static_cast<unsigned>(requestCopy.button_config)
                        ? weakAlert.textFields.firstObject.text ?: @"" : @"";
                    const auto result = keyboard->Finalize(submitted.UTF8String ?: "", button);
                    if (result == Frontend::ValidationError::None) return;
                    NSString* explanation = ValidationMessage(result, requestCopy.max_text_length);
                    // UIAlertController closes its action before the new prompt appears.
                    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 250 * NSEC_PER_MSEC),
                                   dispatch_get_main_queue(), ^{
                        if (auto retry = weak.lock())
                            retry->Present(requestCopy, explanation, submitted);
                    });
                }]];
        };
        switch (request.button_config) {
        case Frontend::ButtonConfig::Triple:
            add(0, @"Cancel", UIAlertActionStyleCancel);
            add(1, @"I Forgot", UIAlertActionStyleDefault);
            add(2, @"OK", UIAlertActionStyleDefault);
            break;
        case Frontend::ButtonConfig::Dual:
            add(0, @"Cancel", UIAlertActionStyleCancel);
            add(1, @"OK", UIAlertActionStyleDefault);
            break;
        case Frontend::ButtonConfig::Single:
            add(0, @"OK", UIAlertActionStyleDefault);
            break;
        case Frontend::ButtonConfig::None:
            add(0, @"Done", UIAlertActionStyleDefault);
            break;
        }
        presenter(alert);
    }

    std::function<void(UIAlertController*)> presenter;
    std::string pending_error;
};

} // namespace

std::shared_ptr<Frontend::SoftwareKeyboard> CreateSoftwareKeyboard(
    std::function<void(UIAlertController*)> presenter) {
    return std::make_shared<NativeKeyboard>(std::move(presenter));
}

} // namespace Cara::iOS
