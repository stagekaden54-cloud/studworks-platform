#include "studworks/http.hpp"

#import <Foundation/Foundation.h>

namespace studworks {

HttpResponse apple_http_request(const std::string& method, const std::string& url, const std::string& body,
                                const std::string& content_type, int timeout_ms) {
    HttpResponse response;
    @autoreleasepool {
        NSString* url_text = [NSString stringWithUTF8String:url.c_str()];
        NSURL* ns_url = [NSURL URLWithString:url_text];
        if (!ns_url) {
            response.error = "invalid URL";
            return response;
        }
        NSMutableURLRequest* request = [NSMutableURLRequest requestWithURL:ns_url];
        request.HTTPMethod = [NSString stringWithUTF8String:method.c_str()];
        request.timeoutInterval = timeout_ms > 0 ? (timeout_ms / 1000.0) : 8.0;
        if (!body.empty()) {
            request.HTTPBody = [NSData dataWithBytes:body.data() length:body.size()];
            if (!content_type.empty()) {
                [request setValue:[NSString stringWithUTF8String:content_type.c_str()] forHTTPHeaderField:@"Content-Type"];
            }
        }

        dispatch_semaphore_t done = dispatch_semaphore_create(0);
        __block NSData* response_data = nil;
        __block NSURLResponse* url_response = nil;
        __block NSError* response_error = nil;
        NSURLSessionDataTask* task =
            [[NSURLSession sharedSession] dataTaskWithRequest:request
                                            completionHandler:^(NSData* data, NSURLResponse* resp, NSError* error) {
                                              response_data = data;
                                              url_response = resp;
                                              response_error = error;
                                              dispatch_semaphore_signal(done);
                                            }];
        [task resume];
        const dispatch_time_t wait = dispatch_time(DISPATCH_TIME_NOW, static_cast<int64_t>(timeout_ms) * NSEC_PER_MSEC);
        if (dispatch_semaphore_wait(done, wait) != 0) {
            [task cancel];
            response.error = "HTTP request timed out";
            return response;
        }
        if (response_error) {
            response.error = response_error.localizedDescription.UTF8String;
            return response;
        }
        if ([url_response isKindOfClass:[NSHTTPURLResponse class]]) {
            response.status = static_cast<int>(((NSHTTPURLResponse*)url_response).statusCode);
        }
        if (response_data.length > 0) {
            response.body.assign(static_cast<const char*>(response_data.bytes), response_data.length);
        }
    }
    return response;
}

}  // namespace studworks
