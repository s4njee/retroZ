#pragma once

#include "platform/Https.h"

namespace retroz::platform {

HttpsResponse httpsError(HttpsError error, std::string message = {});
// Implemented by the platform's TLS client. Certificate and host checks use the OS defaults.
// Redirects are returned to the caller as HTTP status codes.
HttpsResponse httpsGet(const HttpsRequest& request, std::stop_token stop);

} // namespace retroz::platform
