#pragma once
#include <openxr/openxr.h>

namespace txvr::startup {
// Callers provide only fixed step names. Keep paths and runtime-supplied strings out of player logs.
inline const char* reason(XrResult result) noexcept {
    switch(result) {
    case XR_SUCCESS: return "success";
    case XR_ERROR_VALIDATION_FAILURE: return "runtime rejected the OpenXR request";
    case XR_ERROR_RUNTIME_FAILURE: return "runtime failure";
    case XR_ERROR_OUT_OF_MEMORY: return "out of memory";
    case XR_ERROR_API_VERSION_UNSUPPORTED: return "runtime does not support this OpenXR version";
    case XR_ERROR_INITIALIZATION_FAILED: return "runtime did not initialise";
    case XR_ERROR_FUNCTION_UNSUPPORTED: return "required OpenXR function is unavailable";
    case XR_ERROR_FEATURE_UNSUPPORTED: return "runtime does not support this feature";
    case XR_ERROR_EXTENSION_NOT_PRESENT: return "required OpenXR extension is missing";
    case XR_ERROR_LIMIT_REACHED: return "runtime limit reached, close other VR sessions";
    case XR_ERROR_INSTANCE_LOST: return "OpenXR instance lost, restart the headset software";
    case XR_ERROR_SYSTEM_INVALID: return "headset system ID is no longer valid";
    case XR_ERROR_SESSION_LOST: return "headset session lost";
    case XR_ERROR_REFERENCE_SPACE_UNSUPPORTED: return "runtime does not support the requested tracking space";
    case XR_ERROR_FORM_FACTOR_UNAVAILABLE: return "headset not connected or asleep";
    case XR_ERROR_FORM_FACTOR_UNSUPPORTED: return "runtime has no headset support";
    case XR_ERROR_RUNTIME_UNAVAILABLE: return "runtime cannot be loaded or is not running";
    case XR_ERROR_GRAPHICS_DEVICE_INVALID: return "graphics device refused, check the headset GPU";
    case XR_ERROR_GRAPHICS_REQUIREMENTS_CALL_MISSING: return "graphics requirements were not queried";
    case XR_ERROR_SWAPCHAIN_FORMAT_UNSUPPORTED: return "runtime rejected the image format";
    case XR_ERROR_VIEW_CONFIGURATION_TYPE_UNSUPPORTED: return "runtime rejected the view configuration";
    default: return "unrecognized OpenXR result, include this line in your report";
    }
}
}
