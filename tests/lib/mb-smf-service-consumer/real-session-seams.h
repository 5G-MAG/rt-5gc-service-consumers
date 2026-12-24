#ifndef _MB_SMF_SC_REAL_SESSION_SEAMS_H_
#define _MB_SMF_SC_REAL_SESSION_SEAMS_H_
/*
 * License: 5G-MAG Public License (v1.0)
 *
 * For full license terms please see the LICENSE file distributed with this
 * program. If this file is missing then the license can be retrieved from
 * https://drive.google.com/file/d/1cinCiA778IErENZ3JN52VFW-1ffHpx7Z/view
 *
 * The seams of mb-smf-sc-session-tests: the library sources are compiled as they are, and what they would put on the
 * wire is taken from the SBI transaction before it is sent. A test then reads the request that the library built.
 */
#include <stdbool.h>
#include <stddef.h>

#include "ogs-sbi.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Forget the requests recorded so far (and free them) */
void ut_sent_clear(void);
/** Number of requests that the library has sent since ut_sent_clear() */
size_t ut_sent_count(void);
/** The n-th request sent (0 is the first), owned by the seam */
const ogs_sbi_request_t *ut_sent_request(size_t n);
/** The service the n-th request was sent to */
OpenAPI_service_name_e ut_sent_service(size_t n);
/** Whether the n-th request was handed over for a discovery by the NRF only (ogs_sbi_discover_only()), its MB-SMF to be chosen by the caller */
bool ut_sent_discover_only(size_t n);
/** Whether the discovery of the n-th request asks for one TAI, and that TAI when it does (`tai` may be NULL) */
bool ut_sent_discovery_tai(size_t n, ogs_5gs_tai_t *tai);

#ifdef __cplusplus
}
#endif

#endif /* _MB_SMF_SC_REAL_SESSION_SEAMS_H_ */
