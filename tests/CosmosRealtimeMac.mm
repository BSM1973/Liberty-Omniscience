#import <Foundation/Foundation.h>

namespace juce { class AudioProcessor; }
bool cosmosTestRealtimeEnduranceAH12(juce::AudioProcessor&);

// Scope the timing request to the standalone QA process. The plug-in and its
// host keep their normal scheduling. The same monotonic deadlines still apply.
bool cosmosTestRealtimeMac(juce::AudioProcessor& processor) {
    @autoreleasepool {
        __block bool passed = false;
        [[NSProcessInfo processInfo]
            performActivityWithOptions:(NSActivityUserInitiated | NSActivityLatencyCritical)
            reason:@"Omniscience AH12 paced audio qualification"
            usingBlock:^{
                passed = cosmosTestRealtimeEnduranceAH12(processor);
            }];
        return passed;
    }
}
