// SPDX-License-Identifier: GPL-2.0-or-later
// Private Apple Nearby guest. All UIKit work stays on the main queue.
- (void)askDownloadPlayCode {
    [self dismissViewControllerAnimated:YES completion:^{
        UIAlertController* prompt = [UIAlertController alertControllerWithTitle:@"Download Play"
            message:@"Enter the 12-digit code on the other device."
            preferredStyle:UIAlertControllerStyleAlert];
        [prompt addTextFieldWithConfigurationHandler:^(UITextField* field) {
            field.keyboardType = UIKeyboardTypeNumberPad;
            field.placeholder = @"Nearby code";
        }];
        __weak UIAlertController* weakPrompt = prompt;
        [prompt addAction:[UIAlertAction actionWithTitle:@"Cancel" style:UIAlertActionStyleCancel
            handler:^(UIAlertAction*) { [self resumeFromMenu]; }]];
        [prompt addAction:[UIAlertAction actionWithTitle:@"Find Game" style:UIAlertActionStyleDefault
            handler:^(UIAlertAction*) {
                NSString* code = [weakPrompt.textFields.firstObject.text stringByReplacingOccurrencesOfString:@" " withString:@""];
                [self joinDownloadPlay:code];
            }]];
        [self presentViewController:prompt animated:YES completion:nil];
    }];
}

- (void)joinDownloadPlay:(NSString*)code {
    if (running || openingGame || saveSync.busy || stateSync.busy || !relayClient) return;
    if (worker.joinable()) worker.join();
    Network::RelayClient::Config config;
    config.endpoint = "cara-nearby://join";
    config.room = code.UTF8String ?: "";
    if (config.room.size() != 12 || config.room.find_first_not_of("0123456789") != std::string::npos ||
        !relayClient->Connect(std::move(config))) {
        [self shellError:@"Download Play" message:@"Check the 12-digit Nearby code and try again."];
        return;
    }
    [self ensureLibrary];
    if (gameScoped) [gameURL stopAccessingSecurityScopedResource];
    gameScoped = NO;
    gameURL = nil;
    pendingLibraryState = nil;
    CaraGameOverrides = nil;
    [self applySavedPlayPolicy];
    [self startROM:[NSURL URLWithString:@"cara-dlp://nearby/Guest"] showOnlineRooms:NO zip:nullptr];
    sessionNotice = @"Looking for a nearby game…";
    [self updateSessionPresentation];
}

- (Frontend::Apple::DownloadPlay::Observer)downloadObserver:(unsigned)session {
    Frontend::Apple::DownloadPlay::Observer observer;
    observer.cancelled = [self] { return self->stop.load(); };
    observer.confirm = [self,session](const Service::DLP::Advertisement& ad) {
        NSString* name = [[NSString alloc] initWithCharacters:(const unichar*)ad.name.data()
                                                      length:ad.name.size()] ?: @"Nearby game";
        NSLog(@"Download Play discovered %016llX", (unsigned long long)ad.title_id);
        // A QA launch may pin a particular title. Transfer still requires an
        // independent file digest before any package bytes can be accepted.
        if (std::getenv("CARA_DLP_ROOM") && std::getenv("CARA_DLP_CHILD_ID")) return true;
        auto answer = std::make_shared<std::atomic<int>>(0);
        dispatch_async(dispatch_get_main_queue(), ^{
            if (self->stop || session != self->sessionGeneration || self.presentedViewController) {
                answer->store(-1);
                return;
            }
            UIAlertController* prompt = [UIAlertController alertControllerWithTitle:name
                message:@"Join this game? The guest copy is temporary."
                preferredStyle:UIAlertControllerStyleAlert];
            [prompt addAction:[UIAlertAction actionWithTitle:@"Cancel" style:UIAlertActionStyleCancel
                handler:^(UIAlertAction*) { [self resumeFromMenu]; answer->store(-1); }]];
            [prompt addAction:[UIAlertAction actionWithTitle:@"Join" style:UIAlertActionStyleDefault
                handler:^(UIAlertAction*) { [self resumeFromMenu]; answer->store(1); }]];
            [self presentViewController:prompt animated:YES completion:nil];
        });
        const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(60);
        while (!answer->load() && !self->stop && self->relayClient->IsNearby() &&
               std::chrono::steady_clock::now() < until)
            std::this_thread::sleep_for(std::chrono::milliseconds(30));
        return answer->load() == 1 && !self->stop;
    };
    observer.progress = [self,session](unsigned percent) {
        dispatch_async(dispatch_get_main_queue(), ^{
            if (session != self->sessionGeneration || self->stop) return;
            self->sessionNotice = percent < 100 ?
                [NSString stringWithFormat:@"Receiving guest game · %u%%", percent] : @"Waiting for the host…";
            [self updateSessionPresentation];
        });
    };
    return observer;
}
