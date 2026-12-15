/* Announces the network name from Settings, so that other devices can open http://hamclock.local:8081.
 *
 * Asks iOS's own mDNS service for one extra host name. The Android and Vega apps run their own
 * responder instead; on iOS that would need a multicast entitlement from Apple.
 */

#include "HamClockEngine.h"

#if defined(__APPLE__)

#include <arpa/inet.h>
#include <dispatch/dispatch.h>
#include <dns_sd.h>
#include <stdio.h>
#include <string>

static DNSServiceRef service;           // all of this is used on the main thread only
static std::string base, host;
static struct in_addr address;
static int suffix;
static bool confirmed, denied;

static void announce (void);

static void announced (DNSServiceRef, DNSRecordRef, DNSServiceFlags, DNSServiceErrorType err, void *)
{
    confirmed = err == kDNSServiceErr_NoError;
    denied = err == kDNSServiceErr_PolicyDenied;
    if (err == kDNSServiceErr_NameConflict && suffix < 9) {
        suffix++;
        dispatch_async_f (dispatch_get_main_queue(), nullptr, [] (void *) { if (service) announce(); });
    } else if (err != kDNSServiceErr_NoError) {
        printf ("iOS: mDNS %s: error %d\n", host.c_str(), (int) err);
    }
}

static void announce (void)
{
    if (service)
        DNSServiceRefDeallocate (service);
    service = nullptr;
    confirmed = false;
    host = base + (suffix > 1 ? "-" + std::to_string (suffix) : "") + ".local";

    DNSRecordRef record;
    if (DNSServiceCreateConnection (&service) != kDNSServiceErr_NoError) {
        service = nullptr;
        return;
    }
    DNSServiceErrorType err = DNSServiceSetDispatchQueue (service, dispatch_get_main_queue());
    if (err == kDNSServiceErr_NoError)
        err = DNSServiceRegisterRecord (service, &record, kDNSServiceFlagsUnique, kDNSServiceInterfaceIndexAny,
                        host.c_str(), kDNSServiceType_A, kDNSServiceClass_IN, sizeof(address), &address, 120,
                        announced, nullptr);
    if (err != kDNSServiceErr_NoError)
        announced (nullptr, nullptr, 0, err, nullptr);
}

extern "C" void hc_mdns_start (const char *name, const char *ipv4)
{
    hc_mdns_stop();
    if (!name || !name[0] || !ipv4 || inet_pton (AF_INET, ipv4, &address) != 1)
        return;
    base = name;
    suffix = 1;
    announce();
}

extern "C" void hc_mdns_stop (void)
{
    if (service)
        DNSServiceRefDeallocate (service);
    service = nullptr;
    confirmed = denied = false;
}

extern "C" const char *hc_mdns_host (void)
{
    return (confirmed ? host.c_str() : "");
}

extern "C" bool hc_mdns_denied (void)
{
    return (denied);
}

#endif // __APPLE__
