#include "platform/HttpsTransport.h"

#import <Foundation/Foundation.h>

#include <exception>
#include <utility>

using retroz::platform::HttpsError;
using retroz::platform::httpsError;
using retroz::platform::HttpsResponse;

@interface RetrozHttpsCollector : NSObject <NSURLSessionDataDelegate> {
@public
    HttpsResponse response;
    std::size_t limit;
    dispatch_semaphore_t done;
}
@end

@implementation RetrozHttpsCollector
- (void)URLSession:(NSURLSession*)session
                          task:(NSURLSessionTask*)task
    willPerformHTTPRedirection:(NSHTTPURLResponse*)redirect
                    newRequest:(NSURLRequest*)request
             completionHandler:(void (^)(NSURLRequest*))completionHandler {
    (void)session;
    (void)task;
    (void)redirect;
    (void)request;
    completionHandler(nil);
}

- (void)URLSession:(NSURLSession*)session
              dataTask:(NSURLSessionDataTask*)task
    didReceiveResponse:(NSURLResponse*)received
     completionHandler:(void (^)(NSURLSessionResponseDisposition))completionHandler {
    (void)session;
    (void)task;
    if (![received isKindOfClass:[NSHTTPURLResponse class]]) {
        response = httpsError(HttpsError::Transport, "No HTTP response");
        completionHandler(NSURLSessionResponseCancel);
        return;
    }
    const auto* http = static_cast<NSHTTPURLResponse*>(received);
    response.status = static_cast<unsigned>(http.statusCode);
    if (received.expectedContentLength > 0 &&
        static_cast<std::uint64_t>(received.expectedContentLength) > limit) {
        response = httpsError(HttpsError::TooLarge);
        completionHandler(NSURLSessionResponseCancel);
        return;
    }
    completionHandler(NSURLSessionResponseAllow);
}

- (void)URLSession:(NSURLSession*)session
          dataTask:(NSURLSessionDataTask*)task
    didReceiveData:(NSData*)data {
    (void)session;
    if (response.error != HttpsError::None) return;
    if (data.length > limit - response.body.size()) {
        response = httpsError(HttpsError::TooLarge);
        [task cancel];
        return;
    }
    if (data.length == 0) return;
    try {
        const auto* bytes = static_cast<const std::uint8_t*>(data.bytes);
        response.body.insert(response.body.end(), bytes, bytes + data.length);
    } catch (const std::exception& e) {
        response = httpsError(HttpsError::Transport, e.what());
        [task cancel];
    }
}

- (void)URLSession:(NSURLSession*)session
                    task:(NSURLSessionTask*)task
    didCompleteWithError:(NSError*)error {
    (void)session;
    (void)task;
    if (response.error == HttpsError::None && error) {
        if (error.code == NSURLErrorTimedOut) {
            response = httpsError(HttpsError::Timeout);
        } else if (error.code == NSURLErrorCancelled) {
            response = httpsError(HttpsError::Cancelled);
        } else {
            const char* message = error.localizedDescription.UTF8String;
            response =
                httpsError(HttpsError::Transport, message ? message : "HTTPS request failed");
        }
    }
    dispatch_semaphore_signal(done);
}
@end

namespace retroz::platform {

HttpsResponse httpsGet(const HttpsRequest& request, std::stop_token stop) {
    @autoreleasepool {
        if (stop.stop_requested()) return httpsError(HttpsError::Cancelled);
        NSString* address = [[NSString alloc] initWithBytes:request.url.data()
                                                     length:request.url.size()
                                                   encoding:NSUTF8StringEncoding];
        NSURL* url = address ? [NSURL URLWithString:address] : nil;
        if (!url || ![url.scheme isEqualToString:@"https"] || !url.host.length || url.user ||
            url.password) {
            return httpsError(HttpsError::InvalidRequest);
        }

        auto* collector = [RetrozHttpsCollector new];
        collector->limit = request.maxBytes;
        collector->done = dispatch_semaphore_create(0);
        auto* config = [NSURLSessionConfiguration ephemeralSessionConfiguration];
        config.timeoutIntervalForResource = std::chrono::duration<double>(request.timeout).count();
        config.timeoutIntervalForRequest = config.timeoutIntervalForResource;
        config.HTTPCookieStorage = nil;
        config.URLCredentialStorage = nil;
        config.URLCache = nil;
        config.HTTPAdditionalHeaders = @{@"User-Agent" : @"retroZ"};

        auto* session = [NSURLSession sessionWithConfiguration:config
                                                      delegate:collector
                                                 delegateQueue:nil];
        auto* task = [session dataTaskWithURL:url];
        [task resume];
        const std::stop_callback cancel(stop, [task] { [task cancel]; });
        dispatch_semaphore_wait(collector->done, DISPATCH_TIME_FOREVER);
        [session finishTasksAndInvalidate];
        return std::move(collector->response);
    }
}

} // namespace retroz::platform
