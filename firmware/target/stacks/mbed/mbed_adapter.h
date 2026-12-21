/* Shared by the Mbed OS adapters: they use the C++ classes of Mbed OS, as an
 * application does. The bench core is C.
 *
 * A callback of Mbed OS is an object that can carry one argument of the
 * application: callback(function, argument). Where an application hands it over
 * with the call that starts a request, the adapter lets it carry the buffer of
 * the request. The driver keeps the object with the request, so the callback
 * names its request.
 */
#ifndef MBED_ADAPTER_H
#define MBED_ADAPTER_H

#include "mbed.h"

extern "C" {
#include "adapter.h"
}

#define ARRAY_SIZE(array) (sizeof(array) / sizeof((array)[0]))

#endif
