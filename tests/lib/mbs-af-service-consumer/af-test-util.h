#ifndef _MBS_AF_SC_TEST_UTIL_H_
#define _MBS_AF_SC_TEST_UTIL_H_
/*
 * License: 5G-MAG Public License (v1.0)
 *
 * For full license terms please see the LICENSE file distributed with this
 * program. If this file is missing then the license can be retrieved from
 * https://drive.google.com/file/d/1cinCiA778IErENZ3JN52VFW-1ffHpx7Z/view
 *
 * Helpers for the tests of the messages between an AF and the NEF or PCF.
 */
#include <string.h>
#include <strings.h>

#include "ogs-core.h"
#include "ogs-sbi.h"

#include "mbs-af-service-consumer.h"

#define AF_API_ROOT "https://nef.example.com:7777"

/* an array as the string argument of the UT_STR macros, without the warning that its address is never NULL */
#define AF_STR(x) ((const char*)(x))

/* the text contains the given text (the UT_STR_MATCHES macro of unit-test.h compiles a regular expression for each use) */
#define AF_CONTAINS(TEXT, NEEDLE) do { \
        const char *af_text_ = (const char*)(TEXT); \
        if (!af_text_ || !strstr(af_text_, (NEEDLE))) { \
            fprintf(stderr, "expected " #TEXT " to contain \"%s\", result \"%s\"\n", (NEEDLE), af_text_ ? af_text_ : "<null>"); \
            return false; \
        } \
    } while (0)

static inline const char *af_test_header(ogs_hash_t *headers, const char *name)
{
    ogs_hash_index_t *hi;

    if (!headers) return NULL;
    for (hi = ogs_hash_first(headers); hi; hi = ogs_hash_next(hi)) {
        if (!strcasecmp(ogs_hash_this_key(hi), name)) return ogs_hash_this_val(hi);
    }
    return NULL;
}

/* A response as the SBI client hands it to the AF */
static inline ogs_sbi_response_t *af_test_response(int status, const char *content_type, const char *location,
                                                   const char *body)
{
    ogs_sbi_response_t *rsp = ogs_sbi_response_new();

    rsp->status = status;
    if (content_type) ogs_sbi_header_set(rsp->http.headers, OGS_SBI_CONTENT_TYPE, content_type);
    if (location) ogs_sbi_header_set(rsp->http.headers, OGS_SBI_LOCATION, location);
    if (body) {
        rsp->http.content = ogs_strdup(body);
        rsp->http.content_length = strlen(body);
    }
    return rsp;
}

/* A notification request as the SBI server hands it to the AF */
static inline ogs_sbi_request_t *af_test_notification(const char *method, const char *content_type, const char *body)
{
    ogs_sbi_request_t *req = ogs_sbi_request_new();

    req->h.method = ogs_strdup(method);
    if (content_type) ogs_sbi_header_set(req->http.headers, OGS_SBI_CONTENT_TYPE, content_type);
    if (body) {
        req->http.content = ogs_strdup(body);
        req->http.content_length = strlen(body);
    }
    return req;
}

#endif /* _MBS_AF_SC_TEST_UTIL_H_ */
