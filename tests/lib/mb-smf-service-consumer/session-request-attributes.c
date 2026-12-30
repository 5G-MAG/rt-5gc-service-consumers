/*
 * License: 5G-MAG Public License (v1.0)
 *
 * For full license terms please see the LICENSE file distributed with this
 * program. If this file is missing then the license can be retrieved from
 * https://drive.google.com/file/d/1cinCiA778IErENZ3JN52VFW-1ffHpx7Z/view
 *
 * The attributes of the MbsSession and of the MbsSessionSubscription that the consumer library puts in its Nmbsmf_MBSSession
 * requests, as the table of TS 29.571 names them: the attribute name, its data type and its value are those of the wire (the JSON
 * that the library built, read as JSON, not through the OpenAPI model that built it). Where the pinned OpenAPI file and a Python
 * with PyYAML and jsonschema are at hand the request is validated against its schema as well.
 * Baseline: TS 29.571 V19.8.0
 * Baseline: TS 29.532 V19.3.0
 */
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <regex.h>
#include <unistd.h>
#include <sys/wait.h>

#include "ogs-core.h"
#include "ogs-sbi.h"

#include "context.h"
#include "priv_mbs-session.h"
#include "priv_mbs-status-subscription.h"
#include "priv_mbs-media-comp.h"
#include "priv_mbs-service-area.h"
#include "priv_ext-mbs-service-area.h"
#include "civic-address.h"
#include "priv_tmgi.h"
#include "mbs-service-info.h"
#include "mbs-media-comp.h"
#include "mbs-media-info.h"
#include "mbs-qos-req.h"
#include "mbs-service-area.h"
#include "flow-description.h"
#include "arp.h"
#include "ncgi-tai.h"
#include "ncgi.h"
#include "tai.h"
#include "mbs-fsa-id.h"
#include "priv_associated-session-id.h"
#include "ssm-addr.h"
#include "nmbsmf-mbs-session-build.h"

#include "real-session-seams.h"
#include "unit-test.h"

#ifndef UT_OPENAPI_VALIDATOR
#define UT_OPENAPI_VALIDATOR "openapi_validate.py"
#endif

/*
 * Validation of a JSON document against components.schemas.<schema> of a pinned 3GPP OpenAPI file, by openapi_validate.py.
 * Returns 1 for valid, 0 for invalid (the reasons are printed) and -1 when the check could not run (the notice says why):
 * a test that only reaches -1 has not checked the schema, and says so.
 */
static int __openapi_check(const char *spec, const char *version, const char *file, const char *schema, const cJSON *json)
{
    const char *tmpdir = getenv("TMPDIR");
    const char *home = getenv("HOME");
    char in_path[512], out_path[560], yaml[768], root[512], cmd[3072];
    char *text;
    int fd, rc;
    FILE *out;

    if (!tmpdir || !*tmpdir) tmpdir = "/tmp";
    if (!home || !*home) {
        fprintf(stderr, "notice: schema check of %s not run (no HOME)\n", schema);
        return -1;
    }
    snprintf(root, sizeof(root), "%s/.local/share/standards/3gpp/Rel-19", home);
    snprintf(yaml, sizeof(yaml), "%s/TS_%s/%s/%s", root, spec, version, file);
    if (access(yaml, R_OK) != 0 || access("/usr/bin/python3", X_OK) != 0 || access(UT_OPENAPI_VALIDATOR, R_OK) != 0) {
        fprintf(stderr, "notice: schema check of %s not run (%s, /usr/bin/python3 or the validator is missing)\n", schema, yaml);
        return -1;
    }

    snprintf(in_path, sizeof(in_path), "%s/ut-openapi-XXXXXX", tmpdir);
    fd = mkstemp(in_path);
    if (fd < 0) return -1;
    text = cJSON_PrintUnformatted(json);
    if (!text || write(fd, text, strlen(text)) < 0) {
        close(fd);
        unlink(in_path);
        if (text) cJSON_free(text);
        return -1;
    }
    cJSON_free(text);
    close(fd);

    snprintf(out_path, sizeof(out_path), "%s.out", in_path);
    snprintf(cmd, sizeof(cmd), "/usr/bin/python3 -I '%s' '%s' '%s' '%s' < '%s' > '%s' 2>&1",
             UT_OPENAPI_VALIDATOR, yaml, schema, root, in_path, out_path);
    rc = system(cmd);
    rc = (rc != -1 && WIFEXITED(rc)) ? WEXITSTATUS(rc) : 255;

    if (rc != 0) {
        out = fopen(out_path, "r");
        if (out) {
            char line[1024];
            if (rc == 3) {
                fprintf(stderr, "notice: schema check of %s not run (PyYAML or jsonschema is missing)\n", schema);
            } else {
                fprintf(stderr, "the document is not a valid %s (%s):\n", schema, file);
                while (fgets(line, sizeof(line), out)) fputs(line, stderr);
            }
            fclose(out);
        }
    }
    unlink(in_path);
    unlink(out_path);
    return rc == 0 ? 1 : (rc == 3 ? -1 : 0);
}

/* The schema check: a failing document fails the test, a check that could not run does not */
#define UT_SCHEMA_VALID(SPEC, VERSION, FILE, SCHEMA, JSON) \
    UT_INT_NOT_EQUAL(__openapi_check(SPEC, VERSION, FILE, SCHEMA, JSON), 0)
#define UT_CREATE_REQ_VALID(JSON) \
    UT_SCHEMA_VALID("29.532", "19.3.0", "TS29532_Nmbsmf_MBSSession.yaml", "CreateReqData", JSON)
#define UT_STATUS_SUBSCRIBE_VALID(JSON) \
    UT_SCHEMA_VALID("29.532", "19.3.0", "TS29532_Nmbsmf_MBSSession.yaml", "StatusSubscribeReqData", JSON)

/**** helpers ****/

/* Whether the text matches the extended regular expression (the UT_STR_MATCHES() of the harness passes no match data to PCRE2, so
 * it never matches) */
static bool __matches(const char *text, const char *pattern)
{
    regex_t re;
    bool ok;

    if (!text) return false;
    if (regcomp(&re, pattern, REG_EXTENDED | REG_NOSUB) != 0) return false;
    ok = (regexec(&re, text, 0, NULL, 0) == 0);
    regfree(&re);
    return ok;
}

static const cJSON *__get(const cJSON *object, const char *name)
{
    return object ? cJSON_GetObjectItemCaseSensitive((cJSON*)object, name) : NULL;
}

/* The body of a request that the library built, as JSON (the caller deletes it); the request is freed. */
static cJSON *__body_of(ogs_sbi_request_t *req)
{
    cJSON *json;

    if (!req) return NULL;
    json = req->http.content ? cJSON_Parse(req->http.content) : NULL;
    ogs_sbi_request_free(req);
    return json;
}

/* The MbsSession of the Create request of a session (inside `*whole`, which the caller deletes) */
static const cJSON *__create_mbs_session(_priv_mbs_session_t *session, cJSON **whole)
{
    *whole = __body_of(_nmbsmf_mbs_session_build_create((void*)session, NULL));
    return __get(*whole, "mbsSession");
}

static void __set_ssm(_priv_mbs_session_t *session)
{
    struct in_addr source, dest;

    inet_pton(AF_INET, "10.0.0.1", &source);
    inet_pton(AF_INET, "232.1.1.1", &dest);
    session->session.ssm = ogs_calloc(1, sizeof(*session->session.ssm));
    session->session.ssm->family = AF_INET;
    session->session.ssm->source.ipv4 = source;
    session->session.ssm->dest_mc.ipv4 = dest;
}

/* A TMGI of the application: it is not freed with the session */
static void __set_tmgi(_priv_mbs_session_t *session)
{
    _priv_tmgi_t *tmgi = _tmgi_create(NULL, NULL);

    _tmgi_set_mbs_service_id(tmgi, "00A1B2");
    _tmgi_set_plmn(tmgi, 262, 1);
    session->session.tmgi = _priv_tmgi_to_public(tmgi);
    session->session.tmgi_req = false;
}

static void __delete_session(_priv_mbs_session_t *session)
{
    if (session->session.tmgi && !session->session.tmgi_req) {
        _tmgi_free(_priv_tmgi_from_public(session->session.tmgi));
        session->session.tmgi = NULL;
    }
    _mbs_session_delete(session);
}

/* A session that the MB-SMF can identify (NOTE 1 of the MbsSession type): an SSM */
static _priv_mbs_session_t *__new_session(mb_smf_sc_mbs_service_type_e type)
{
    _priv_mbs_session_t *session = _mbs_session_new();

    session->session.service_type = type;
    __set_ssm(session);
    return session;
}

static _priv_mbs_status_subscription_t *__new_subscription(int flags, const char *notify_uri)
{
    _priv_mbs_status_subscription_t *subsc = ogs_calloc(1, sizeof(*subsc));

    subsc->flags = flags;
    subsc->cache = ogs_calloc(1, sizeof(*subsc->cache));
    if (notify_uri) subsc->cache->notif_url = ogs_strdup(notify_uri);
    /* a server is not started for these requests: the notification address of the subscription is the one given */
    subsc->cache->notif_server = (ogs_sbi_server_t*)subsc;
    return subsc;
}

static void __free_subscription(_priv_mbs_status_subscription_t *subsc)
{
    if (subsc->correlation_id) ogs_free(subsc->correlation_id);
    if (subsc->cache->notif_url) ogs_free(subsc->cache->notif_url);
    ogs_free(subsc->cache);
    ogs_free(subsc);
}

/* The status subscription request that the library builds for a subscription of a session, as JSON (the caller deletes it) */
static cJSON *__subscription_request(_priv_mbs_session_t *session, _priv_mbs_status_subscription_t *subsc)
{
    return __body_of(_nmbsmf_mbs_session_build_status_subscription_create((void*)session, (void*)subsc));
}

static bool __is_string(const cJSON *item, const char *value)
{
    return cJSON_IsString(item) && item->valuestring && !strcmp(item->valuestring, value);
}

/**** MbsSession (TS 29.571 clause 5.9.4.6), in the Create request ****/

/*
 * Case 050b5722b7e1: the S-NSSAI of the session is the attribute snssai, a Snssai (sst as an integer, sd as six hexadecimal
 * digits, left out where the S-NSSAI has none); a session without one sends none.
 * Basis: TS 29.571 V19.8.0 clause 5.9.4.6: “Represents the S-NSSAI”
 */
static bool test_050b5722b7e1_snssai(unit_test_ctx *ctx)
{
    _priv_mbs_session_t *session = __new_session(MBS_SERVICE_TYPE_MULTICAST);
    cJSON *whole = NULL;
    const cJSON *mbs_session;
    const cJSON *snssai;

    mbs_session = __create_mbs_session(session, &whole);
    UT_PTR_NOT_NULL(mbs_session);
    UT_PTR_NULL(__get(mbs_session, "snssai"));
    cJSON_Delete(whole);

    session->session.snssai = ogs_calloc(1, sizeof(*session->session.snssai));
    session->session.snssai->sst = 2;
    session->session.snssai->sd.v = 0x0A0B0C;
    mbs_session = __create_mbs_session(session, &whole);
    UT_PTR_NOT_NULL(mbs_session);
    snssai = __get(mbs_session, "snssai");
    UT_PTR_NOT_NULL(snssai);
    UT_BOOL_TRUE(cJSON_IsNumber(__get(snssai, "sst")));
    UT_INT_EQUAL((int)__get(snssai, "sst")->valuedouble, 2);
    UT_BOOL_TRUE(__is_string(__get(snssai, "sd"), "0A0B0C") || __is_string(__get(snssai, "sd"), "0a0b0c"));
    UT_CREATE_REQ_VALID(whole);
    cJSON_Delete(whole);

    /* an S-NSSAI without an SD has no sd */
    session->session.snssai->sd.v = OGS_S_NSSAI_NO_SD_VALUE;
    mbs_session = __create_mbs_session(session, &whole);
    snssai = __get(mbs_session, "snssai");
    UT_PTR_NOT_NULL(snssai);
    UT_INT_EQUAL((int)__get(snssai, "sst")->valuedouble, 2);
    UT_PTR_NULL(__get(snssai, "sd"));
    cJSON_Delete(whole);

    __delete_session(session);
    return true;
}

/*
 * Case 3e3d4e805db8: the DNN of the session is the attribute dnn, a string; a session without one sends none.
 * Basis: TS 29.571 V19.8.0 clause 5.9.4.6: “Represents the DNN”
 */
static bool test_3e3d4e805db8_dnn(unit_test_ctx *ctx)
{
    _priv_mbs_session_t *session = __new_session(MBS_SERVICE_TYPE_MULTICAST);
    cJSON *whole = NULL;
    const cJSON *mbs_session;

    mbs_session = __create_mbs_session(session, &whole);
    UT_PTR_NOT_NULL(mbs_session);
    UT_PTR_NULL(__get(mbs_session, "dnn"));
    cJSON_Delete(whole);

    session->session.dnn = ogs_strdup("mbs.example");
    mbs_session = __create_mbs_session(session, &whole);
    UT_BOOL_TRUE(__is_string(__get(mbs_session, "dnn"), "mbs.example"));
    UT_CREATE_REQ_VALID(whole);
    cJSON_Delete(whole);

    __delete_session(session);
    return true;
}

/*
 * Case 315f7e412a12 and a0e9b2859b52: the start time and the termination time of the session are the attributes startTime and
 * terminationTime, DateTime values in UTC; the one is not sent as the other, and neither is sent where the session has none.
 * Basis: TS 29.571 V19.8.0 clause 5.9.4.6: “Represents the MBS session start time.”
 * Basis: TS 29.571 V19.8.0 clause 5.9.4.6: “Represents the MBS session termination time.”
 */
static bool test_315f7e412a12_a0e9b2859b52_start_and_termination_time(unit_test_ctx *ctx)
{
    _priv_mbs_session_t *session = __new_session(MBS_SERVICE_TYPE_BROADCAST);
    cJSON *whole = NULL;
    const cJSON *mbs_session;

    mbs_session = __create_mbs_session(session, &whole);
    UT_PTR_NOT_NULL(mbs_session);
    UT_PTR_NULL(__get(mbs_session, "startTime"));
    UT_PTR_NULL(__get(mbs_session, "terminationTime"));
    cJSON_Delete(whole);

    /* only the start time */
    session->session.start_time = ogs_calloc(1, sizeof(*session->session.start_time));
    *session->session.start_time = ogs_time_from_sec(1763394645); /* 2025-11-17T15:50:45Z */
    mbs_session = __create_mbs_session(session, &whole);
    UT_BOOL_TRUE(cJSON_IsString(__get(mbs_session, "startTime")));
    UT_BOOL_TRUE(__matches(__get(mbs_session, "startTime")->valuestring, "^2025-11-17T15:50:45(\\.[0-9]+)?Z$"));
    UT_PTR_NULL(__get(mbs_session, "terminationTime"));
    cJSON_Delete(whole);

    /* both, the termination time later than the start time */
    session->session.termination_time = ogs_calloc(1, sizeof(*session->session.termination_time));
    *session->session.termination_time = ogs_time_from_sec(1763398245); /* 2025-11-17T16:50:45Z */
    mbs_session = __create_mbs_session(session, &whole);
    UT_BOOL_TRUE(__matches(__get(mbs_session, "startTime")->valuestring, "^2025-11-17T15:50:45(\\.[0-9]+)?Z$"));
    UT_BOOL_TRUE(cJSON_IsString(__get(mbs_session, "terminationTime")));
    UT_BOOL_TRUE(__matches(__get(mbs_session, "terminationTime")->valuestring, "^2025-11-17T16:50:45(\\.[0-9]+)?Z$"));
    UT_CREATE_REQ_VALID(whole);
    cJSON_Delete(whole);

    /* only the termination time */
    ogs_free(session->session.start_time);
    session->session.start_time = NULL;
    mbs_session = __create_mbs_session(session, &whole);
    UT_PTR_NULL(__get(mbs_session, "startTime"));
    UT_BOOL_TRUE(cJSON_IsString(__get(mbs_session, "terminationTime")));
    cJSON_Delete(whole);

    __delete_session(session);
    return true;
}

/*
 * Case 0958eac8a055: the activity status of a multicast MBS session is the attribute activityStatus, ACTIVE or INACTIVE; a session
 * that has none sends none.
 * Basis: TS 29.571 V19.8.0 clause 5.9.4.6: “Contains the session activity status (active or inactive).”
 */
static bool test_0958eac8a055_activity_status(unit_test_ctx *ctx)
{
    _priv_mbs_session_t *session = __new_session(MBS_SERVICE_TYPE_MULTICAST);
    cJSON *whole = NULL;
    const cJSON *mbs_session;

    mbs_session = __create_mbs_session(session, &whole);
    UT_PTR_NOT_NULL(mbs_session);
    UT_PTR_NULL(__get(mbs_session, "activityStatus"));
    cJSON_Delete(whole);

    session->session.activity_status = MBS_SESSION_ACTIVITY_STATUS_ACTIVE;
    mbs_session = __create_mbs_session(session, &whole);
    UT_BOOL_TRUE(__is_string(__get(mbs_session, "activityStatus"), "ACTIVE"));
    UT_CREATE_REQ_VALID(whole);
    cJSON_Delete(whole);

    session->session.activity_status = MBS_SESSION_ACTIVITY_STATUS_INACTIVE;
    mbs_session = __create_mbs_session(session, &whole);
    UT_BOOL_TRUE(__is_string(__get(mbs_session, "activityStatus"), "INACTIVE"));
    cJSON_Delete(whole);

    __delete_session(session);
    return true;
}

/*
 * Case 163a4775cdba: a session that asks for an ingress transport address sends ingressTunAddrReq as the boolean true; one that
 * does not ask sends no request (the attribute left out or false, the default).
 * Basis: TS 29.571 V19.8.0 clause 5.9.4.6: “true: an ingress transport address is requested”
 */
static bool test_163a4775cdba_ingress_tun_addr_req(unit_test_ctx *ctx)
{
    _priv_mbs_session_t *session = __new_session(MBS_SERVICE_TYPE_MULTICAST);
    cJSON *whole = NULL;
    const cJSON *mbs_session;
    const cJSON *request;

    session->session.tunnel_req = true;
    mbs_session = __create_mbs_session(session, &whole);
    UT_PTR_NOT_NULL(mbs_session);
    request = __get(mbs_session, "ingressTunAddrReq");
    UT_PTR_NOT_NULL(request);
    UT_BOOL_TRUE(cJSON_IsTrue(request));
    UT_CREATE_REQ_VALID(whole);
    cJSON_Delete(whole);

    session->session.tunnel_req = false;
    mbs_session = __create_mbs_session(session, &whole);
    request = __get(mbs_session, "ingressTunAddrReq");
    UT_BOOL_FALSE(cJSON_IsTrue(request));
    cJSON_Delete(whole);

    __delete_session(session);
    return true;
}

/*
 * Case 3dddc0a9347a: the Create request of a location dependent MBS session carries locationDependent set to true (always present
 * for such a session); a session that is not location dependent does not send true.
 * Basis: TS 29.571 V19.8.0 clause 5.9.4.6: “This IE shall be present and set to true for a Location dependent MBS session.”
 */
static bool test_3dddc0a9347a_location_dependent(unit_test_ctx *ctx)
{
    _priv_mbs_session_t *session = __new_session(MBS_SERVICE_TYPE_MULTICAST);
    cJSON *whole = NULL;
    const cJSON *mbs_session;

    session->session.location_dependent = true;
    mbs_session = __create_mbs_session(session, &whole);
    UT_PTR_NOT_NULL(mbs_session);
    UT_PTR_NOT_NULL(__get(mbs_session, "locationDependent"));
    UT_BOOL_TRUE(cJSON_IsTrue(__get(mbs_session, "locationDependent")));
    UT_CREATE_REQ_VALID(whole);
    cJSON_Delete(whole);

    session->session.location_dependent = false;
    mbs_session = __create_mbs_session(session, &whole);
    UT_BOOL_FALSE(cJSON_IsTrue(__get(mbs_session, "locationDependent")));
    cJSON_Delete(whole);

    __delete_session(session);
    return true;
}

/*
 * Case 538aaa0cc990: the SSM of a session that the MBS session identifier does not carry, here a broadcast session (whose identifier
 * is a TMGI) with an SSM for its content, is the attribute ssm of the MbsSession, with the source and the destination address;
 * a session without an SSM sends none, at the top or in the identifier.
 * Basis: TS 29.571 V19.8.0 clause 5.9.4.6: “Source specific IP multicast address”
 */
static bool test_538aaa0cc990_ssm(unit_test_ctx *ctx)
{
    _priv_mbs_session_t *session = __new_session(MBS_SERVICE_TYPE_BROADCAST);
    cJSON *whole = NULL;
    const cJSON *mbs_session;
    const cJSON *ssm;

    __set_tmgi(session);
    mbs_session = __create_mbs_session(session, &whole);
    UT_PTR_NOT_NULL(mbs_session);
    ssm = __get(mbs_session, "ssm");
    UT_PTR_NOT_NULL(ssm);
    UT_BOOL_TRUE(__is_string(__get(__get(ssm, "sourceIpAddr"), "ipv4Addr"), "10.0.0.1"));
    UT_BOOL_TRUE(__is_string(__get(__get(ssm, "destIpAddr"), "ipv4Addr"), "232.1.1.1"));
    /* the identifier of a broadcast session is the TMGI */
    UT_PTR_NOT_NULL(__get(__get(mbs_session, "mbsSessionId"), "tmgi"));
    UT_PTR_NULL(__get(__get(mbs_session, "mbsSessionId"), "ssm"));
    UT_CREATE_REQ_VALID(whole);
    cJSON_Delete(whole);

    /* an IPv6 SSM */
    ogs_free(session->session.ssm);
    session->session.ssm = ogs_calloc(1, sizeof(*session->session.ssm));
    session->session.ssm->family = AF_INET6;
    inet_pton(AF_INET6, "2001:db8::1", &session->session.ssm->source.ipv6);
    inet_pton(AF_INET6, "ff3e::8000:1", &session->session.ssm->dest_mc.ipv6);
    mbs_session = __create_mbs_session(session, &whole);
    ssm = __get(mbs_session, "ssm");
    UT_PTR_NOT_NULL(ssm);
    UT_BOOL_TRUE(__is_string(__get(__get(ssm, "sourceIpAddr"), "ipv6Addr"), "2001:db8::1"));
    UT_BOOL_TRUE(__is_string(__get(__get(ssm, "destIpAddr"), "ipv6Addr"), "ff3e::8000:1"));
    UT_PTR_NULL(__get(__get(ssm, "sourceIpAddr"), "ipv4Addr"));
    cJSON_Delete(whole);

    /* without one */
    ogs_free(session->session.ssm);
    session->session.ssm = NULL;
    mbs_session = __create_mbs_session(session, &whole);
    UT_PTR_NULL(__get(mbs_session, "ssm"));
    cJSON_Delete(whole);

    __delete_session(session);
    return true;
}

/*
 * Case 304559fcb830: the MBS session identifier of the Create request is the attribute mbsSessionId, with the TMGI and the SSM
 * that identify a multicast session; a session that has neither sends none (it asks for a TMGI instead).
 * Basis: TS 29.571 V19.8.0 clause 5.9.4.6: “MBS session identifier (TMGI and/or SSM, and NID for an SNPN)”
 */
static bool test_304559fcb830_mbs_session_id(unit_test_ctx *ctx)
{
    _priv_mbs_session_t *session = __new_session(MBS_SERVICE_TYPE_MULTICAST);
    cJSON *whole = NULL;
    const cJSON *mbs_session;
    const cJSON *id;

    __set_tmgi(session);
    mbs_session = __create_mbs_session(session, &whole);
    UT_PTR_NOT_NULL(mbs_session);
    id = __get(mbs_session, "mbsSessionId");
    UT_PTR_NOT_NULL(id);
    UT_BOOL_TRUE(cJSON_IsObject(id));
    UT_BOOL_TRUE(__is_string(__get(__get(__get(id, "ssm"), "destIpAddr"), "ipv4Addr"), "232.1.1.1"));
    UT_BOOL_TRUE(__is_string(__get(__get(id, "tmgi"), "mbsServiceId"), "00A1B2"));
    UT_CREATE_REQ_VALID(whole);
    cJSON_Delete(whole);

    /* neither: the session asks for a TMGI and has no identifier to send */
    ogs_free(session->session.ssm);
    session->session.ssm = NULL;
    _tmgi_free(_priv_tmgi_from_public(session->session.tmgi));
    session->session.tmgi = NULL;
    session->session.tmgi_req = true;
    mbs_session = __create_mbs_session(session, &whole);
    UT_PTR_NOT_NULL(mbs_session);
    UT_PTR_NULL(__get(mbs_session, "mbsSessionId"));
    UT_BOOL_TRUE(cJSON_IsTrue(__get(mbs_session, "tmgiAllocReq")));
    UT_CREATE_REQ_VALID(whole);
    cJSON_Delete(whole);

    __delete_session(session);
    return true;
}

/*
 * Case a8c820ab40d7: the MBS session identifier that is sent holds the TMGI, the SSM or both, never neither: a multicast session
 * sends the one it has, and a broadcast session, whose SSM is not part of its identifier, sends no identifier at all where it has
 * no TMGI (an empty identifier would break the rule).
 * Basis: TS 29.571 V19.8.0 clause 5.9.4.1: “NOTE: At least one of the tmgi IE and ssm IE shall be present.”
 */
static bool test_a8c820ab40d7_session_id_has_a_tmgi_or_an_ssm(unit_test_ctx *ctx)
{
    cJSON *whole = NULL;
    const cJSON *id;
    _priv_mbs_session_t *session = __new_session(MBS_SERVICE_TYPE_MULTICAST);

    /* the SSM only */
    id = __get(__create_mbs_session(session, &whole), "mbsSessionId");
    UT_PTR_NOT_NULL(id);
    UT_PTR_NOT_NULL(__get(id, "ssm"));
    UT_PTR_NULL(__get(id, "tmgi"));
    UT_CREATE_REQ_VALID(whole);
    cJSON_Delete(whole);

    /* the TMGI only */
    ogs_free(session->session.ssm);
    session->session.ssm = NULL;
    __set_tmgi(session);
    id = __get(__create_mbs_session(session, &whole), "mbsSessionId");
    UT_PTR_NOT_NULL(id);
    UT_PTR_NOT_NULL(__get(id, "tmgi"));
    UT_PTR_NULL(__get(id, "ssm"));
    UT_CREATE_REQ_VALID(whole);
    cJSON_Delete(whole);
    __delete_session(session);

    /* a broadcast session with an SSM and without a TMGI: no identifier, the TMGI is requested */
    session = __new_session(MBS_SERVICE_TYPE_BROADCAST);
    session->session.tmgi_req = true;
    id = __get(__create_mbs_session(session, &whole), "mbsSessionId");
    UT_PTR_NULL(id);
    UT_PTR_NOT_NULL(__get(__get(whole, "mbsSession"), "ssm"));
    UT_CREATE_REQ_VALID(whole);
    cJSON_Delete(whole);
    __delete_session(session);

    return true;
}

/*
 * Case 2f9e289a9ef7: the TMGI of the session identifier is a Tmgi: the MBS service ID as six hexadecimal digits and the PLMN ID
 * (mcc and mnc) of the TMGI.
 * Basis: TS 29.571 V19.8.0 clause 5.9.4.1: “TMGI identifying the MBS session (NOTE)”
 */
static bool test_2f9e289a9ef7_tmgi(unit_test_ctx *ctx)
{
    _priv_mbs_session_t *session = _mbs_session_new();
    cJSON *whole = NULL;
    const cJSON *tmgi;

    session->session.service_type = MBS_SERVICE_TYPE_BROADCAST;
    __set_tmgi(session);
    tmgi = __get(__get(__create_mbs_session(session, &whole), "mbsSessionId"), "tmgi");
    UT_PTR_NOT_NULL(tmgi);
    UT_BOOL_TRUE(__is_string(__get(tmgi, "mbsServiceId"), "00A1B2"));
    UT_BOOL_TRUE(__is_string(__get(__get(tmgi, "plmnId"), "mcc"), "262"));
    UT_BOOL_TRUE(__is_string(__get(__get(tmgi, "plmnId"), "mnc"), "01"));
    UT_CREATE_REQ_VALID(whole);
    cJSON_Delete(whole);

    __delete_session(session);
    return true;
}

/* An MBS service area of the library with a TAI and, where `with_cell`, a cell of another TAI */
static mb_smf_sc_mbs_service_area_t *__new_service_area(bool with_tai, bool with_cell)
{
    mb_smf_sc_mbs_service_area_t *area = mb_smf_sc_mbs_service_area_new();

    if (with_tai) {
        ogs_list_add(&area->tais, mb_smf_sc_tai_new(262, 1, 0x000102, NULL));
    }
    if (with_cell) {
        mb_smf_sc_tai_t *tai = mb_smf_sc_tai_new(262, 2, 0x000203, NULL);
        mb_smf_sc_ncgi_t *ncgi = mb_smf_sc_ncgi_new_values(262, 2, 0x123456789ULL, NULL);
        mb_smf_sc_ncgi_tai_t *ncgi_tai = mb_smf_sc_ncgi_tai_new_values(tai, ncgi);
        ogs_list_add(&area->ncgi_tais, ncgi_tai);
        mb_smf_sc_tai_free(tai);
        mb_smf_sc_ncgi_delete(ncgi);
    }
    return area;
}

/*
 * Case 5ace58fcd774: the MBS service area of a location dependent session is the attribute mbsServiceArea of the Create request;
 * a session without one, or with an area that has no TAI and no cell, sends none.
 * Basis: TS 29.571 V19.8.0 clause 5.9.4.6: “Contains the MBS Service Area”
 */
static bool test_5ace58fcd774_mbs_service_area(unit_test_ctx *ctx)
{
    _priv_mbs_session_t *session = __new_session(MBS_SERVICE_TYPE_MULTICAST);
    cJSON *whole = NULL;
    const cJSON *mbs_session;
    const cJSON *tai;

    session->session.location_dependent = true;
    mbs_session = __create_mbs_session(session, &whole);
    UT_PTR_NOT_NULL(mbs_session);
    UT_PTR_NULL(__get(mbs_session, "mbsServiceArea"));
    cJSON_Delete(whole);

    session->session.mbs_service_area = __new_service_area(false, false);
    mbs_session = __create_mbs_session(session, &whole);
    UT_PTR_NULL(__get(mbs_session, "mbsServiceArea"));
    cJSON_Delete(whole);
    _mbs_service_area_free(session->session.mbs_service_area);

    session->session.mbs_service_area = __new_service_area(true, false);
    mbs_session = __create_mbs_session(session, &whole);
    UT_PTR_NOT_NULL(__get(mbs_session, "mbsServiceArea"));
    tai = cJSON_GetArrayItem((cJSON*)__get(__get(mbs_session, "mbsServiceArea"), "taiList"), 0);
    UT_PTR_NOT_NULL(tai);
    UT_BOOL_TRUE(__is_string(__get(__get(tai, "plmnId"), "mcc"), "262"));
    UT_BOOL_TRUE(__is_string(__get(__get(tai, "plmnId"), "mnc"), "01"));
    UT_BOOL_TRUE(cJSON_IsString(__get(tai, "tac")));
    UT_CREATE_REQ_VALID(whole);
    cJSON_Delete(whole);

    __delete_session(session);
    return true;
}

/*
 * Case 8dbcf46398fc and e9596548be9e and 2f48caf838a1: the MBS service area is sent as the union of the cells of its TAIs and of its
 * cells: the TAIs are the attribute taiList (a list of Tai), the cells are the attribute ncgiList (a list of NcgiTai, each cell list
 * with the TAI that it belongs to), and at least one of the two is present; a list that the area does not have is not sent.
 * Basis: TS 29.571 V19.8.0 clause 5.9.4.4: “List of NR cell ids with their pertaining TAIs (NOTE 1, NOTE 3).”
 * Basis: TS 29.571 V19.8.0 clause 5.9.4.4: “List of tracking area Ids (NOTE 1).”
 * Basis: TS 29.571 V19.8.0 clause 5.9.4.4: “At least one of the ncgiList IE and taiList IE shall be present.”
 */
static bool test_8dbcf46398fc_e9596548be9e_2f48caf838a1_tai_list_and_ncgi_list(unit_test_ctx *ctx)
{
    _priv_mbs_session_t *session = __new_session(MBS_SERVICE_TYPE_BROADCAST);
    cJSON *whole = NULL;
    const cJSON *area;
    const cJSON *ncgi_tai;
    const cJSON *cell;

    /* TAIs only */
    session->session.mbs_service_area = __new_service_area(true, false);
    area = __get(__create_mbs_session(session, &whole), "mbsServiceArea");
    UT_PTR_NOT_NULL(area);
    UT_BOOL_TRUE(cJSON_IsArray(__get(area, "taiList")));
    UT_INT_EQUAL(cJSON_GetArraySize((cJSON*)__get(area, "taiList")), 1);
    UT_PTR_NULL(__get(area, "ncgiList"));
    cJSON_Delete(whole);
    _mbs_service_area_free(session->session.mbs_service_area);

    /* cells only */
    session->session.mbs_service_area = __new_service_area(false, true);
    area = __get(__create_mbs_session(session, &whole), "mbsServiceArea");
    UT_PTR_NOT_NULL(area);
    UT_PTR_NULL(__get(area, "taiList"));
    UT_BOOL_TRUE(cJSON_IsArray(__get(area, "ncgiList")));
    UT_INT_EQUAL(cJSON_GetArraySize((cJSON*)__get(area, "ncgiList")), 1);
    ncgi_tai = cJSON_GetArrayItem((cJSON*)__get(area, "ncgiList"), 0);
    UT_BOOL_TRUE(__is_string(__get(__get(__get(ncgi_tai, "tai"), "plmnId"), "mnc"), "02"));
    UT_BOOL_TRUE(cJSON_IsArray(__get(ncgi_tai, "cellList")));
    cell = cJSON_GetArrayItem((cJSON*)__get(ncgi_tai, "cellList"), 0);
    UT_PTR_NOT_NULL(cell);
    UT_BOOL_TRUE(cJSON_IsString(__get(cell, "nrCellId")));
    UT_BOOL_TRUE(__matches(__get(cell, "nrCellId")->valuestring, "^0*123456789$"));
    UT_CREATE_REQ_VALID(whole);
    cJSON_Delete(whole);
    _mbs_service_area_free(session->session.mbs_service_area);

    /* both */
    session->session.mbs_service_area = __new_service_area(true, true);
    area = __get(__create_mbs_session(session, &whole), "mbsServiceArea");
    UT_PTR_NOT_NULL(__get(area, "taiList"));
    UT_PTR_NOT_NULL(__get(area, "ncgiList"));
    UT_CREATE_REQ_VALID(whole);
    cJSON_Delete(whole);

    __delete_session(session);
    return true;
}

/*
 * Case 1f68f016cd67: an external MBS service area is made of geographic areas or of civic addresses, never of neither, and is for
 * N33: the Create request of the library over Nmbsmf does not carry it, and a session that holds an area with nothing in it sends
 * none (not an empty one).
 * Basis: TS 29.571 V19.8.0 clause 5.9.4.11: “NOTE: Either the geographicAreaList IE or the civicAddressList IE shall be present.”
 */
static bool test_1f68f016cd67_external_service_area_has_one_of_its_lists(unit_test_ctx *ctx)
{
    _priv_mbs_session_t *session = __new_session(MBS_SERVICE_TYPE_MULTICAST);
    cJSON *whole = NULL;
    const cJSON *mbs_session;

    session->session.ext_mbs_service_area = _ext_mbs_service_area_new();
    mbs_session = __create_mbs_session(session, &whole);
    UT_PTR_NOT_NULL(mbs_session);
    UT_PTR_NULL(__get(mbs_session, "extMbsServiceArea"));
    cJSON_Delete(whole);

    /* an area with a civic address is refused: no request, so no empty or half area on the wire */
    {
        mb_smf_sc_civic_address_t *address = mb_smf_sc_civic_address_new();
        address->country = ogs_strdup("FR");
        ogs_list_add(&session->session.ext_mbs_service_area->civic_addresses, address);
    }
    UT_PTR_NULL(_nmbsmf_mbs_session_build_create((void*)session, NULL));

    /* the conversion keeps the one list that the area has */
    {
        OpenAPI_external_mbs_service_area_t *api_area = _ext_mbs_service_area_to_openapi(session->session.ext_mbs_service_area);
        cJSON *json;

        UT_PTR_NOT_NULL(api_area);
        json = OpenAPI_external_mbs_service_area_convertToJSON(api_area);
        UT_PTR_NOT_NULL(json);
        UT_BOOL_TRUE(cJSON_IsArray(__get(json, "civicAddressList")));
        UT_PTR_NULL(__get(json, "geographicAreaList"));
        UT_SCHEMA_VALID("29.571", "19.8.0", "TS29571_CommonData.yaml", "ExternalMbsServiceArea", json);
        cJSON_Delete(json);
        OpenAPI_external_mbs_service_area_free(api_area);
    }

    __delete_session(session);
    return true;
}

/**** MbsSessionSubscription (TS 29.571 clause 5.9.4.7) ****/

/*
 * Case 5722e1cb5733 and 0e5065bf5223: the subscription to the status events of a session that is created with it goes in the
 * attribute mbsSessionSubsc of the Create request, without an MBS session identifier of its own (the session in the request
 * is the one); a session without a subscription sends none.
 * Basis: TS 29.571 V19.8.0 clause 5.9.4.6: “Contains the parameters to request the creation of a subscription to one or more MBS session status event(s).”
 * Basis: TS 29.571 V19.8.0 clause 5.9.4.7: “This IE shall be present, except for an MBS session subscription request that is sent within an MBS session creation request.”
 */
static bool test_5722e1cb5733_0e5065bf5223_subscription_within_the_create_request(unit_test_ctx *ctx)
{
    _priv_mbs_session_t *session = __new_session(MBS_SERVICE_TYPE_MULTICAST);
    _priv_mbs_status_subscription_t *subsc = __new_subscription(MBS_SESSION_EVENT_BROADCAST_DELIVERY_STATUS,
                                                                "http://127.0.0.1:7777/notify/1");
    cJSON *whole = NULL;
    const cJSON *mbs_session;
    const cJSON *subscription;

    mbs_session = __create_mbs_session(session, &whole);
    UT_PTR_NOT_NULL(mbs_session);
    UT_PTR_NULL(__get(mbs_session, "mbsSessionSubsc"));
    cJSON_Delete(whole);

    ogs_list_add(&session->new_subscriptions, subsc);
    mbs_session = __create_mbs_session(session, &whole);
    subscription = __get(mbs_session, "mbsSessionSubsc");
    UT_PTR_NOT_NULL(subscription);
    UT_BOOL_TRUE(cJSON_IsObject(subscription));
    UT_PTR_NULL(__get(subscription, "mbsSessionId"));
    UT_BOOL_TRUE(cJSON_IsArray(__get(subscription, "eventList")));
    UT_CREATE_REQ_VALID(whole);
    cJSON_Delete(whole);
    ogs_list_remove(&session->new_subscriptions, subsc);

    /* the subscription that is made on its own names the session */
    {
        cJSON *request = __subscription_request(session, subsc);
        UT_PTR_NOT_NULL(request);
        UT_PTR_NOT_NULL(__get(__get(__get(request, "subscription"), "mbsSessionId"), "ssm"));
        UT_STATUS_SUBSCRIBE_VALID(request);
        cJSON_Delete(request);
    }

    __free_subscription(subsc);
    __delete_session(session);
    return true;
}

/*
 * Case f36bdc3a9844: the events that the consumer subscribed to are the array eventList of MbsSessionEvent values, one entry per
 * event, in the Create request and in the subscription request alike.
 * Basis: TS 29.571 V19.8.0 clause 5.9.4.7: “List of MBS session events subscribed”
 */
static bool test_f36bdc3a9844_event_list(unit_test_ctx *ctx)
{
    static const struct {
        int flags;
        const char *events[3];
    } cases[] = {
        { MBS_SESSION_EVENT_MBS_REL_TMGI_EXPIRY, { "MBS_REL_TMGI_EXPIRY", NULL, NULL } },
        { MBS_SESSION_EVENT_BROADCAST_DELIVERY_STATUS, { "BROADCAST_DELIVERY_STATUS", NULL, NULL } },
        { MBS_SESSION_EVENT_INGRESS_TUNNEL_ADD_CHANGE, { "INGRESS_TUNNEL_ADD_CHANGE", NULL, NULL } },
        { MBS_SESSION_EVENT_MBS_REL_TMGI_EXPIRY | MBS_SESSION_EVENT_BROADCAST_DELIVERY_STATUS |
          MBS_SESSION_EVENT_INGRESS_TUNNEL_ADD_CHANGE,
          { "MBS_REL_TMGI_EXPIRY", "BROADCAST_DELIVERY_STATUS", "INGRESS_TUNNEL_ADD_CHANGE" } }
    };
    size_t i, j;

    for (i = 0; i < sizeof(cases)/sizeof(cases[0]); i++) {
        _priv_mbs_session_t *session = __new_session(MBS_SERVICE_TYPE_MULTICAST);
        _priv_mbs_status_subscription_t *subsc = __new_subscription(cases[i].flags, "http://127.0.0.1:7777/notify/1");
        cJSON *request = __subscription_request(session, subsc);
        const cJSON *events;
        size_t expected = 0;

        while (expected < 3 && cases[i].events[expected]) expected++;
        UT_PTR_NOT_NULL(request);
        events = __get(__get(request, "subscription"), "eventList");
        UT_PTR_NOT_NULL(events);
        UT_BOOL_TRUE(cJSON_IsArray(events));
        UT_SIZE_T_EQUAL((size_t)cJSON_GetArraySize((cJSON*)events), expected);
        for (j = 0; j < expected; j++) {
            UT_BOOL_TRUE(__is_string(__get(cJSON_GetArrayItem((cJSON*)events, j), "eventType"), cases[i].events[j]));
        }
        UT_STATUS_SUBSCRIBE_VALID(request);
        cJSON_Delete(request);

        /* the same events in the Create request */
        ogs_list_add(&session->new_subscriptions, subsc);
        {
            cJSON *whole = NULL;
            const cJSON *in_create = __get(__get(__create_mbs_session(session, &whole), "mbsSessionSubsc"), "eventList");

            UT_PTR_NOT_NULL(in_create);
            UT_SIZE_T_EQUAL((size_t)cJSON_GetArraySize((cJSON*)in_create), expected);
            cJSON_Delete(whole);
        }
        ogs_list_remove(&session->new_subscriptions, subsc);
        __free_subscription(subsc);
        __delete_session(session);
    }
    return true;
}

/*
 * Case 0c8359643b03 and 5c9da18e181c and 5f70f7aabdb9: the subscription request holds the URI where the consumer receives the
 * notifications (notifyUri, mandatory), the correlation ID that the consumer chose (notifyCorrelationId, only where it chose one)
 * and the NF instance ID of the consumer (nfcInstanceId, where there is one).
 * Basis: TS 29.571 V19.8.0 clause 5.9.4.7: “URI where the NF service consumer requests to receive MBS session notifications.”
 * Basis: TS 29.571 V19.8.0 clause 5.9.4.7: “Notification Correlation ID”
 * Basis: TS 29.571 V19.8.0 clause 5.9.4.7: “NF Instance ID of the NF Service Consumer This IE shall be present if available.”
 */
static bool test_0c8359643b03_5c9da18e181c_5f70f7aabdb9_notify_uri_correlation_id_and_instance_id(unit_test_ctx *ctx)
{
    _priv_mbs_session_t *session = __new_session(MBS_SERVICE_TYPE_MULTICAST);
    _priv_mbs_status_subscription_t *subsc = __new_subscription(MBS_SESSION_EVENT_MBS_REL_TMGI_EXPIRY, "http://127.0.0.1:7777/n/42");
    cJSON *request;
    const cJSON *subscription;
    const char *nf_instance_id = NF_INSTANCE_ID(ogs_sbi_self()->nf_instance);

    /* only the notification address and the events are set by the consumer */
    request = __subscription_request(session, subsc);
    UT_PTR_NOT_NULL(request);
    subscription = __get(request, "subscription");
    UT_BOOL_TRUE(__is_string(__get(subscription, "notifyUri"), "http://127.0.0.1:7777/n/42")); /* 0c8359643b03 */
    UT_PTR_NULL(__get(subscription, "notifyCorrelationId")); /* 5c9da18e181c */
    UT_PTR_NOT_NULL(nf_instance_id);
    UT_BOOL_TRUE(__is_string(__get(subscription, "nfcInstanceId"), nf_instance_id)); /* 5f70f7aabdb9 */
    UT_STATUS_SUBSCRIBE_VALID(request);
    cJSON_Delete(request);

    /* the correlation ID as well */
    subsc->correlation_id = ogs_strdup("corr-17");
    request = __subscription_request(session, subsc);
    UT_PTR_NOT_NULL(request);
    subscription = __get(request, "subscription");
    UT_BOOL_TRUE(__is_string(__get(subscription, "notifyCorrelationId"), "corr-17"));
    UT_STATUS_SUBSCRIBE_VALID(request);
    cJSON_Delete(request);

    __free_subscription(subsc);
    __delete_session(session);
    return true;
}

/*
 * Case 1e931fc42429: the time up to which a subscription is wanted (the expiry time of the subscription, seconds since the epoch in
 * the library) is the attribute expiryTime of the subscription request, a DateTime of that instant in UTC; a subscription that has
 * none sends none.
 * Basis: TS 29.571 V19.8.0 clause 5.9.4.7: “it shall indicate the time up to which the subscription is desired to be kept active”
 */
static bool test_1e931fc42429_expiry_time(unit_test_ctx *ctx)
{
    _priv_mbs_session_t *session = __new_session(MBS_SERVICE_TYPE_MULTICAST);
    _priv_mbs_status_subscription_t *subsc = __new_subscription(MBS_SESSION_EVENT_MBS_REL_TMGI_EXPIRY, "http://127.0.0.1:7777/n/42");
    cJSON *request;

    request = __subscription_request(session, subsc);
    UT_PTR_NOT_NULL(request);
    UT_PTR_NULL(__get(__get(request, "subscription"), "expiryTime"));
    cJSON_Delete(request);

    subsc->expiry_time = (time_t)1763394645; /* 2025-11-17T15:50:45Z */
    request = __subscription_request(session, subsc);
    UT_PTR_NOT_NULL(request);
    UT_BOOL_TRUE(cJSON_IsString(__get(__get(request, "subscription"), "expiryTime")));
    UT_BOOL_TRUE(__matches(__get(__get(request, "subscription"), "expiryTime")->valuestring,
                           "^2025-11-17T15:50:45(\\.[0-9]+)?Z$"));
    UT_STATUS_SUBSCRIBE_VALID(request);
    cJSON_Delete(request);

    __free_subscription(subsc);
    __delete_session(session);
    return true;
}

/**** MbsServiceInfo and what it holds (TS 29.571 clauses 5.9.4.16 to 5.9.4.20) ****/

static uint64_t *__bitrate(uint64_t value)
{
    uint64_t *p = ogs_calloc(1, sizeof(*p));
    *p = value;
    return p;
}

/* A media component of the library: with a flow description, with the media information or with the QoS requirements */
static mb_smf_sc_mbs_media_comp_t *__new_media_comp(int id, bool media_info, bool qos_req)
{
    mb_smf_sc_mbs_media_comp_t *comp = mb_smf_sc_mbs_media_comp_new();
    mb_smf_sc_flow_description_t *flow = mb_smf_sc_flow_description_new();

    comp->id = id;
    flow->string = ogs_strdup("permit out 17 from 10.0.0.1 to 232.1.1.1 5000");
    comp->flow_descriptions = ogs_calloc(1, sizeof(*comp->flow_descriptions));
    ogs_list_add(comp->flow_descriptions, flow);
    comp->mbs_sdf_reserve_priority = 3;
    if (media_info) {
        comp->media_info = mb_smf_sc_mbs_media_info_new();
        comp->media_info->mbs_media_type = MEDIA_TYPE_VIDEO;
        comp->media_info->max_requested_mbs_bandwidth_downlink = __bitrate(8000000);
        comp->media_info->min_requested_mbs_bandwidth_downlink = __bitrate(500000);
        comp->media_info->codecs[0] = ogs_strdup("codec-a");
        comp->media_info->codecs[1] = ogs_strdup("codec-b");
    }
    if (qos_req) {
        comp->mbs_qos_req = mb_smf_sc_mbs_qos_req_new();
        comp->mbs_qos_req->five_qi = 9;
        comp->mbs_qos_req->max_bit_rate = __bitrate(20000000);
        comp->mbs_qos_req->req_mbs_arp = mb_smf_sc_arp_new();
        comp->mbs_qos_req->req_mbs_arp->priority_level = 7;
        comp->mbs_qos_req->req_mbs_arp->preemption_capability = ARP_PREEMPT_CAPABILITY_MAY_PREEMPT;
        comp->mbs_qos_req->req_mbs_arp->preemption_vulnerability = ARP_PREEMPT_VULNERABILITY_NOT_PREEMPTABLE;
    }
    return comp;
}

/* The MbsServiceInfo of the Create request of a session with the media components given (the session owns them) */
static const cJSON *__service_info_json(_priv_mbs_session_t *session, mb_smf_sc_mbs_media_comp_t *comp1,
                                        mb_smf_sc_mbs_media_comp_t *comp2, cJSON **whole)
{
    session->session.mbs_service_info = mb_smf_sc_mbs_service_info_new();
    session->session.mbs_service_info->af_app_id = ogs_strdup("app-id-1");
    session->session.mbs_service_info->mbs_sdf_reserve_priority = 5;
    if (comp1) mb_smf_sc_mbs_service_info_set_mbs_media_comp(session->session.mbs_service_info, comp1);
    if (comp2) mb_smf_sc_mbs_service_info_set_mbs_media_comp(session->session.mbs_service_info, comp2);
    return __get(__create_mbs_session(session, whole), "mbsServInfo");
}

/*
 * Case b0b307b39615 and 0d05377119c1 and 38656187d466: the MBS service information of the session is the attribute mbsServInfo,
 * with the media components as a map whose key is the number of the component and whose entries hold that number as the integer
 * mbsMedCompNum; a session without service information sends none.
 * Basis: TS 29.571 V19.8.0 clause 5.9.4.6: “Contains the MBS Service Information for the MBS session.”
 * Basis: TS 29.571 V19.8.0 clause 5.9.4.16: “The key of the map is the”
 * Basis: TS 29.571 V19.8.0 clause 5.9.4.17: “Contains the ordinal number of the MBS media component.”
 */
static bool test_b0b307b39615_0d05377119c1_38656187d466_service_info_and_its_media_components(unit_test_ctx *ctx)
{
    _priv_mbs_session_t *session = __new_session(MBS_SERVICE_TYPE_BROADCAST);
    cJSON *whole = NULL;
    const cJSON *info;
    const cJSON *comps;
    const cJSON *comp;

    session->session.tmgi_req = true;
    UT_PTR_NULL(__get(__create_mbs_session(session, &whole), "mbsServInfo"));
    cJSON_Delete(whole);

    info = __service_info_json(session, __new_media_comp(1, true, false), __new_media_comp(12, false, true), &whole);
    UT_PTR_NOT_NULL(info);
    comps = __get(info, "mbsMediaComps");
    UT_PTR_NOT_NULL(comps);
    UT_BOOL_TRUE(cJSON_IsObject(comps));
    UT_INT_EQUAL(cJSON_GetArraySize((cJSON*)comps), 2);
    comp = __get(comps, "1");
    UT_PTR_NOT_NULL(comp);
    UT_BOOL_TRUE(cJSON_IsNumber(__get(comp, "mbsMedCompNum")));
    UT_INT_EQUAL((int)__get(comp, "mbsMedCompNum")->valuedouble, 1);
    comp = __get(comps, "12");
    UT_PTR_NOT_NULL(comp);
    UT_INT_EQUAL((int)__get(comp, "mbsMedCompNum")->valuedouble, 12);
    UT_CREATE_REQ_VALID(whole);
    cJSON_Delete(whole);

    __delete_session(session);
    return true;
}

/*
 * Case 67007136a44a and 81e83cba61ca: the AF application identifier and the reservation priority of the service are the attributes
 * afAppId (a string) and mbsSdfResPrio (a ReservPriority, PRIO_1 to PRIO_16) of the MBS service information; they are left out
 * where the session has none.
 * Basis: TS 29.571 V19.8.0 clause 5.9.4.16: “Contains the AF application identifier.”
 * Basis: TS 29.571 V19.8.0 clause 5.9.4.16: “Indicates the reservation priority of the MBS service data flow(s) identified by the”
 */
static bool test_67007136a44a_81e83cba61ca_af_app_id_and_sdf_reservation_priority(unit_test_ctx *ctx)
{
    _priv_mbs_session_t *session = __new_session(MBS_SERVICE_TYPE_MULTICAST);
    cJSON *whole = NULL;
    const cJSON *info;

    info = __service_info_json(session, __new_media_comp(1, true, false), NULL, &whole);
    UT_PTR_NOT_NULL(info);
    UT_BOOL_TRUE(__is_string(__get(info, "afAppId"), "app-id-1"));
    UT_BOOL_TRUE(__is_string(__get(info, "mbsSdfResPrio"), "PRIO_5"));
    UT_CREATE_REQ_VALID(whole);
    cJSON_Delete(whole);

    /* the library keeps 0 for no priority and no application identifier */
    ogs_free(session->session.mbs_service_info->af_app_id);
    session->session.mbs_service_info->af_app_id = NULL;
    session->session.mbs_service_info->mbs_sdf_reserve_priority = 0;
    info = __get(__create_mbs_session(session, &whole), "mbsServInfo");
    UT_PTR_NOT_NULL(info);
    UT_PTR_NULL(__get(info, "afAppId"));
    UT_PTR_NULL(__get(info, "mbsSdfResPrio"));
    cJSON_Delete(whole);

    __delete_session(session);
    return true;
}

/*
 * Case 1f7afccc9f8c and dad418f02b9c and 8527b710425a: a media component sends its flow descriptions as the array mbsFlowDescs
 * of strings, and one of mbsMediaInfo or mbsQoSReq (only one of them may be present, the media information first).
 * Basis: TS 29.571 V19.8.0 clause 5.9.4.17: “Contains the flow description for the MBS Downlink IP flow(s).”
 * Basis: TS 29.571 V19.8.0 clause 5.9.4.17: “Indicates the MBS media information. (NOTE 1)”
 * Basis: TS 29.571 V19.8.0 clause 5.9.4.17: “Contains the MBS QoS requirements. (NOTE 1)”
 * Basis: TS 29.571 V19.8.0 clause 5.9.4.17: “NOTE 1: Only one of these attributes may be present.”
 */
static bool test_1f7afccc9f8c_dad418f02b9c_8527b710425a_flow_descriptions_media_info_or_qos_req(unit_test_ctx *ctx)
{
    _priv_mbs_session_t *session = __new_session(MBS_SERVICE_TYPE_MULTICAST);
    cJSON *whole = NULL;
    const cJSON *comps;
    const cJSON *comp;
    mb_smf_sc_mbs_media_comp_t *both = __new_media_comp(3, true, true);

    comps = __get(__service_info_json(session, __new_media_comp(1, true, false), __new_media_comp(2, false, true), &whole),
                  "mbsMediaComps");
    UT_PTR_NOT_NULL(comps);
    /* the media information only */
    comp = __get(comps, "1");
    UT_PTR_NOT_NULL(comp);
    UT_BOOL_TRUE(cJSON_IsArray(__get(comp, "mbsFlowDescs")));
    UT_INT_EQUAL(cJSON_GetArraySize((cJSON*)__get(comp, "mbsFlowDescs")), 1);
    UT_BOOL_TRUE(__is_string(cJSON_GetArrayItem((cJSON*)__get(comp, "mbsFlowDescs"), 0), "permit out 17 from 10.0.0.1 to 232.1.1.1 5000"));
    UT_BOOL_TRUE(cJSON_IsObject(__get(comp, "mbsMediaInfo")));
    UT_PTR_NULL(__get(comp, "mbsQoSReq"));
    /* the QoS requirements only */
    comp = __get(comps, "2");
    UT_PTR_NOT_NULL(comp);
    UT_BOOL_TRUE(cJSON_IsObject(__get(comp, "mbsQoSReq")));
    UT_PTR_NULL(__get(comp, "mbsMediaInfo"));
    UT_CREATE_REQ_VALID(whole);
    cJSON_Delete(whole);

    /* a component that holds both sends one of them */
    mb_smf_sc_mbs_service_info_set_mbs_media_comp(session->session.mbs_service_info, both);
    comp = __get(__get(__get(__get(__create_mbs_session(session, &whole), "mbsServInfo"), "mbsMediaComps"), "3"), "mbsMediaInfo");
    UT_PTR_NOT_NULL(comp);
    UT_PTR_NULL(__get(__get(__get(__get(__get(whole, "mbsSession"), "mbsServInfo"), "mbsMediaComps"), "3"), "mbsQoSReq"));
    UT_CREATE_REQ_VALID(whole);
    cJSON_Delete(whole);

    __delete_session(session);
    return true;
}

/*
 * Case 456655698604 and 76c072b6bee3 and 9850031d16f5 and e23f260cf044: the media information of a component is the object
 * mbsMediaInfo with the media type mbsMedType (a MediaType), the bandwidths maxReqMbsBwDl and minReqMbsBwDl (BitRate strings, the
 * maximum is not sent as the minimum) and the codecs as an array of one or two strings.
 * Basis: TS 29.571 V19.8.0 clause 5.9.4.20: “Indicates the MBS media type.”
 * Basis: TS 29.571 V19.8.0 clause 5.9.4.20: “Contains the Maximum requested bandwidth.”
 * Basis: TS 29.571 V19.8.0 clause 5.9.4.20: “Contains the Minimum requested bandwidth.”
 * Basis: TS 29.571 V19.8.0 clause 5.9.4.20: “Indicates the codec data.”
 */
static bool test_456655698604_76c072b6bee3_9850031d16f5_e23f260cf044_media_info(unit_test_ctx *ctx)
{
    _priv_mbs_session_t *session = __new_session(MBS_SERVICE_TYPE_MULTICAST);
    cJSON *whole = NULL;
    const cJSON *media_info;
    mb_smf_sc_mbs_media_comp_t *comp = __new_media_comp(1, true, false);

    media_info = __get(__get(__get(__service_info_json(session, comp, NULL, &whole), "mbsMediaComps"), "1"), "mbsMediaInfo");
    UT_PTR_NOT_NULL(media_info);
    UT_BOOL_TRUE(__is_string(__get(media_info, "mbsMedType"), "VIDEO"));
    UT_BOOL_TRUE(cJSON_IsString(__get(media_info, "maxReqMbsBwDl")));
    UT_BOOL_TRUE(cJSON_IsString(__get(media_info, "minReqMbsBwDl")));
    UT_BOOL_TRUE(__matches(__get(media_info, "maxReqMbsBwDl")->valuestring, "^8(\\.0+)? Mbps$|^8000(\\.0+)? Kbps$"));
    UT_BOOL_TRUE(__matches(__get(media_info, "minReqMbsBwDl")->valuestring, "^500(\\.0+)? Kbps$"));
    UT_BOOL_TRUE(cJSON_IsArray(__get(media_info, "codecs")));
    UT_INT_EQUAL(cJSON_GetArraySize((cJSON*)__get(media_info, "codecs")), 2);
    UT_BOOL_TRUE(__is_string(cJSON_GetArrayItem((cJSON*)__get(media_info, "codecs"), 0), "codec-a"));
    UT_BOOL_TRUE(__is_string(cJSON_GetArrayItem((cJSON*)__get(media_info, "codecs"), 1), "codec-b"));
    UT_CREATE_REQ_VALID(whole);
    cJSON_Delete(whole);

    /* one codec, no bandwidth: the array of one entry and no bandwidth attribute */
    ogs_free(comp->media_info->codecs[1]);
    comp->media_info->codecs[1] = NULL;
    ogs_free(comp->media_info->max_requested_mbs_bandwidth_downlink);
    comp->media_info->max_requested_mbs_bandwidth_downlink = NULL;
    ogs_free(comp->media_info->min_requested_mbs_bandwidth_downlink);
    comp->media_info->min_requested_mbs_bandwidth_downlink = NULL;
    media_info = __get(__get(__get(__get(__create_mbs_session(session, &whole), "mbsServInfo"), "mbsMediaComps"), "1"), "mbsMediaInfo");
    UT_PTR_NOT_NULL(media_info);
    UT_INT_EQUAL(cJSON_GetArraySize((cJSON*)__get(media_info, "codecs")), 1);
    UT_PTR_NULL(__get(media_info, "maxReqMbsBwDl"));
    UT_PTR_NULL(__get(media_info, "minReqMbsBwDl"));
    cJSON_Delete(whole);

    __delete_session(session);
    return true;
}

/*
 * Case c422eb357c25 and 99f5808a5f33: the QoS requirements of a component hold the required 5QI under the attribute name 5qi, an
 * integer, and, where the application asked for it, the requested allocation and retention priority as the object reqMbsArp
 * (priority level, preemption capability and vulnerability).
 * Basis: TS 29.571 V19.8.0 clause 5.9.4.19: “Represents the required 5QI.”
 * Basis: TS 29.571 V19.8.0 clause 5.9.4.19: “Indicates the requested allocation and retention priority.”
 */
static bool test_c422eb357c25_99f5808a5f33_qos_req_5qi_and_arp(unit_test_ctx *ctx)
{
    _priv_mbs_session_t *session = __new_session(MBS_SERVICE_TYPE_MULTICAST);
    cJSON *whole = NULL;
    const cJSON *qos;
    const cJSON *arp;
    mb_smf_sc_mbs_media_comp_t *comp = __new_media_comp(1, false, true);

    qos = __get(__get(__get(__service_info_json(session, comp, NULL, &whole), "mbsMediaComps"), "1"), "mbsQoSReq");
    UT_PTR_NOT_NULL(qos);
    UT_BOOL_TRUE(cJSON_IsNumber(__get(qos, "5qi")));
    UT_INT_EQUAL((int)__get(qos, "5qi")->valuedouble, 9);
    arp = __get(qos, "reqMbsArp");
    UT_PTR_NOT_NULL(arp);
    UT_INT_EQUAL((int)__get(arp, "priorityLevel")->valuedouble, 7);
    UT_BOOL_TRUE(__is_string(__get(arp, "preemptCap"), "MAY_PREEMPT"));
    UT_BOOL_TRUE(__is_string(__get(arp, "preemptVuln"), "NOT_PREEMPTABLE"));
    UT_CREATE_REQ_VALID(whole);
    cJSON_Delete(whole);

    /* no ARP asked for: none sent */
    mb_smf_sc_arp_delete(comp->mbs_qos_req->req_mbs_arp);
    comp->mbs_qos_req->req_mbs_arp = NULL;
    qos = __get(__get(__get(__get(__create_mbs_session(session, &whole), "mbsServInfo"), "mbsMediaComps"), "1"), "mbsQoSReq");
    UT_PTR_NOT_NULL(qos);
    UT_INT_EQUAL((int)__get(qos, "5qi")->valuedouble, 9);
    UT_PTR_NULL(__get(qos, "reqMbsArp"));
    cJSON_Delete(whole);

    __delete_session(session);
    return true;
}


/**** the rest of the description of a session, its update and its subscription ****/

/*
 * Case 3c6df434c9e3: the MBS Frequency Selection Area IDs of a broadcast session are sent in the attribute mbsFsaIdList as strings of
 * six hexadecimal digits (the value in hexadecimal representation, with the leading zeros of its 24 bits); a session without any
 * sends none.
 * Basis: TS 29.571 V19.8.0 clause 5.9.4.6: “List of MBS Frequency Selection Area Identifiers, for a broadcast MBS session.”
 */
static bool test_3c6df434c9e3_fsa_ids_are_hexadecimal(unit_test_ctx *ctx)
{
    static const uint32_t ids[] = { 0x000001, 0xABCDEF, 0x0F00AA };
    static const char *const text[] = { "000001", "ABCDEF", "0F00AA" };
    _priv_mbs_session_t *session = __new_session(MBS_SERVICE_TYPE_BROADCAST);
    cJSON *whole = NULL;
    const cJSON *list;
    size_t i;

    session->session.tmgi_req = true;
    UT_PTR_NULL(__get(__create_mbs_session(session, &whole), "mbsFsaIdList"));
    cJSON_Delete(whole);

    for (i = 0; i < 3; i++) {
        mb_smf_sc_mbs_fsa_id_t *fsa_id = mb_smf_sc_mbs_fsa_id_new();
        fsa_id->id = ids[i];
        ogs_list_add(&session->session.mbs_fsa_ids, fsa_id);
    }
    list = __get(__create_mbs_session(session, &whole), "mbsFsaIdList");
    UT_PTR_NOT_NULL(list);
    UT_BOOL_TRUE(cJSON_IsArray(list));
    UT_INT_EQUAL(cJSON_GetArraySize((cJSON*)list), 3);
    for (i = 0; i < 3; i++) {
        const cJSON *entry = cJSON_GetArrayItem((cJSON*)list, (int)i);

        UT_BOOL_TRUE(cJSON_IsString(entry));
        UT_STR_EQUAL(entry->valuestring, text[i]);
    }
    UT_CREATE_REQ_VALID(whole);
    cJSON_Delete(whole);

    __delete_session(session);
    return true;
}

/*
 * Case 6eac65be86b1: the description that an AF gives of an MBS session reaches the MB-SMF in the Create request: the MBS service
 * type, the MBS service information, the request for a TMGI where none is given, the MBS service area, the any UE indication, the
 * start and end time, the MBS session state, the request for an ingress transport address and the request for a location dependent
 * session; for a broadcast session the FSA IDs, the Associated Session ID and the NR RedCap UE information as well.
 * Basis: TS 23.247 V19.3.0 clause 7.1.1.2: “The AF may provide the "Any UE indication" (indicating whether a multicast MBS session is "open to any UEs"), MBS service area, start and end time of the MBS session and MBS session state (active/inactive).”
 */
static bool test_6eac65be86b1_the_description_of_the_session_is_carried(unit_test_ctx *ctx)
{
    _priv_mbs_session_t *session = _mbs_session_new();
    cJSON *whole = NULL;
    const cJSON *mbs_session;

    /* a multicast session, whose TMGI is requested */
    session->session.service_type = MBS_SERVICE_TYPE_MULTICAST;
    session->session.tmgi_req = true;
    session->session.any_ue_ind = true;
    session->session.tunnel_req = true;
    session->session.location_dependent = true;
    session->session.activity_status = MBS_SESSION_ACTIVITY_STATUS_INACTIVE;
    session->session.start_time = ogs_calloc(1, sizeof(*session->session.start_time));
    *session->session.start_time = ogs_time_from_sec(1763394645);
    session->session.termination_time = ogs_calloc(1, sizeof(*session->session.termination_time));
    *session->session.termination_time = ogs_time_from_sec(1763398245);
    session->session.mbs_service_area = __new_service_area(true, false);
    session->session.mbs_service_info = mb_smf_sc_mbs_service_info_new();
    mb_smf_sc_mbs_service_info_set_mbs_media_comp(session->session.mbs_service_info, __new_media_comp(1, true, false));

    mbs_session = __create_mbs_session(session, &whole);
    UT_PTR_NOT_NULL(mbs_session);
    UT_BOOL_TRUE(__is_string(__get(mbs_session, "serviceType"), "MULTICAST"));
    UT_BOOL_TRUE(cJSON_IsTrue(__get(mbs_session, "tmgiAllocReq")));
    UT_BOOL_TRUE(cJSON_IsTrue(__get(mbs_session, "anyUeInd")));
    UT_BOOL_TRUE(cJSON_IsTrue(__get(mbs_session, "ingressTunAddrReq")));
    UT_BOOL_TRUE(cJSON_IsTrue(__get(mbs_session, "locationDependent")));
    UT_BOOL_TRUE(__is_string(__get(mbs_session, "activityStatus"), "INACTIVE"));
    UT_BOOL_TRUE(cJSON_IsString(__get(mbs_session, "startTime")));
    UT_BOOL_TRUE(cJSON_IsString(__get(mbs_session, "terminationTime")));
    UT_PTR_NOT_NULL(__get(mbs_session, "mbsServiceArea"));
    UT_PTR_NOT_NULL(__get(mbs_session, "mbsServInfo"));
    UT_PTR_NULL(__get(mbs_session, "mbsSessionId"));
    UT_CREATE_REQ_VALID(whole);
    cJSON_Delete(whole);
    _mbs_session_delete(session);

    /* a broadcast session */
    session = _mbs_session_new();
    session->session.service_type = MBS_SERVICE_TYPE_BROADCAST;
    session->session.tmgi_req = true;
    session->session.nr_red_cap_ue_info = MBS_SESSION_NR_RED_CAP_UE_INFO_REDCAP_ONLY;
    {
        mb_smf_sc_mbs_fsa_id_t *fsa_id = mb_smf_sc_mbs_fsa_id_new();

        fsa_id->id = 0x42;
        ogs_list_add(&session->session.mbs_fsa_ids, fsa_id);
    }
    session->session.associated_session_id = _associated_session_id_new();
    session->session.associated_session_id->string = ogs_strdup("mocn-session-1");
    mbs_session = __create_mbs_session(session, &whole);
    UT_PTR_NOT_NULL(mbs_session);
    UT_BOOL_TRUE(__is_string(__get(mbs_session, "serviceType"), "BROADCAST"));
    UT_BOOL_TRUE(cJSON_IsArray(__get(mbs_session, "mbsFsaIdList")));
    UT_BOOL_TRUE(__is_string(__get(mbs_session, "associatedSessionId"), "mocn-session-1"));
    UT_PTR_NOT_NULL(__get(mbs_session, "nrRedCapUeInfo"));
    UT_CREATE_REQ_VALID(whole);
    cJSON_Delete(whole);
    _mbs_session_delete(session);
    return true;
}

/*
 * Case 5340e0a40961: a multicast MBS session is created with the information about the session and, where the AF asks for it, the
 * allocation of a TMGI; the creation says whether the session is to be established active or inactive and from when it may be
 * active (the start time).
 * Basis: TS 23.247 V19.3.0 clause 4.3: “The creation may indicate whether the Multicast MBS session may be established in active or inactive state and when a Multicast MBS session can become active.”
 */
static bool test_5340e0a40961_multicast_creation_gives_state_and_start(unit_test_ctx *ctx)
{
    _priv_mbs_session_t *session = _mbs_session_new();
    cJSON *whole = NULL;
    const cJSON *mbs_session;

    session->session.service_type = MBS_SERVICE_TYPE_MULTICAST;
    session->session.tmgi_req = true;
    session->session.activity_status = MBS_SESSION_ACTIVITY_STATUS_INACTIVE;
    session->session.start_time = ogs_calloc(1, sizeof(*session->session.start_time));
    *session->session.start_time = ogs_time_from_sec(1763394645); /* 2025-11-17T15:50:45Z */
    mbs_session = __create_mbs_session(session, &whole);
    UT_PTR_NOT_NULL(mbs_session);
    UT_BOOL_TRUE(__is_string(__get(mbs_session, "serviceType"), "MULTICAST"));
    UT_BOOL_TRUE(cJSON_IsTrue(__get(mbs_session, "tmgiAllocReq")));
    UT_BOOL_TRUE(__is_string(__get(mbs_session, "activityStatus"), "INACTIVE"));
    UT_BOOL_TRUE(__matches(__get(mbs_session, "startTime")->valuestring, "^2025-11-17T15:50:45(\\.[0-9]+)?Z$"));
    UT_CREATE_REQ_VALID(whole);
    cJSON_Delete(whole);

    /* established active, no start time given */
    session->session.activity_status = MBS_SESSION_ACTIVITY_STATUS_ACTIVE;
    ogs_free(session->session.start_time);
    session->session.start_time = NULL;
    mbs_session = __create_mbs_session(session, &whole);
    UT_BOOL_TRUE(__is_string(__get(mbs_session, "activityStatus"), "ACTIVE"));
    UT_PTR_NULL(__get(mbs_session, "startTime"));
    cJSON_Delete(whole);

    _mbs_session_delete(session);
    return true;
}

/*
 * Case 62315b7b37f5 and ffafaa457ff5: a subscription to the notifications of the MB-SMF is created with a POST on the collection of
 * the subscriptions (/mbs-sessions/subscriptions) and updated with a PATCH on the individual subscription
 * (/mbs-sessions/subscriptions/{subscriptionId}), whose media type is JSON Patch.
 * Basis: TS 29.532 V19.3.0 clause 5.3.2.6.2: “When the StatusSubscribe service operation is used for creating a subscription, the NF Service Consumer (e.g. NEF, MBSF or AF) shall subscribe to MB-SMF service notifications by using the HTTP POST method as shown in Figure 5.3.2.6.2-1.”
 * Basis: TS 29.532 V19.3.0 clause 5.3.2.6.3: “When the StatusSubscribe service operation is used for updating a subscription, the NF Service Consumer (e.g. NEF, MBSF or AF) shall update its subscription to MB-SMF notifications by using the HTTP PATCH method as shown in Figure 5.3.2.6.3-1.”
 */
static bool test_62315b7b37f5_ffafaa457ff5_subscription_is_posted_and_patched(unit_test_ctx *ctx)
{
    _priv_mbs_session_t *session = __new_session(MBS_SERVICE_TYPE_MULTICAST);
    _priv_mbs_status_subscription_t *subsc = __new_subscription(MBS_SESSION_EVENT_BROADCAST_DELIVERY_STATUS, "http://127.0.0.1:7777/n/1");
    ogs_sbi_request_t *req;

    session->id = ogs_strdup("session-9");
    subsc->id = ogs_strdup("subscription-4");

    /* the creation: POST on the collection */
    req = _nmbsmf_mbs_session_build_status_subscription_create((void*)session, (void*)subsc);
    UT_PTR_NOT_NULL(req);
    UT_STR_EQUAL(req->h.method, OGS_SBI_HTTP_METHOD_POST);
    UT_STR_EQUAL(req->h.service.name, OGS_SBI_SERVICE_NAME_NMBSMF_MBS_SESSION);
    UT_STR_EQUAL(req->h.resource.component[0], OGS_SBI_RESOURCE_NAME_MBS_SESSIONS);
    UT_STR_EQUAL(req->h.resource.component[1], OGS_SBI_RESOURCE_NAME_SUBSCRIPTIONS);
    UT_STR_NULL(req->h.resource.component[2]);
    ogs_sbi_request_free(req);

    /* the update: PATCH on the individual subscription, as JSON Patch */
    req = _nmbsmf_mbs_session_build_status_subscription_update((void*)session, (void*)subsc);
    UT_PTR_NOT_NULL(req);
    UT_STR_EQUAL(req->h.method, OGS_SBI_HTTP_METHOD_PATCH);
    UT_STR_EQUAL(req->h.service.name, OGS_SBI_SERVICE_NAME_NMBSMF_MBS_SESSION);
    UT_STR_EQUAL(req->h.resource.component[0], OGS_SBI_RESOURCE_NAME_MBS_SESSIONS);
    UT_STR_EQUAL(req->h.resource.component[1], OGS_SBI_RESOURCE_NAME_SUBSCRIPTIONS);
    UT_STR_EQUAL(req->h.resource.component[2], "subscription-4");
    UT_STR_NULL(req->h.resource.component[3]);
    ogs_sbi_request_free(req);

    ogs_free(subsc->id);
    subsc->id = NULL;
    __free_subscription(subsc);
    __delete_session(session);
    return true;
}

/*
 * Case d6282331577c: the StatusSubscribe request is a POST on the collection of the subscriptions of the MB-SMF
 * (/mbs-sessions/subscriptions), not on an individual subscription, and its body is the StatusSubscribeReqData data structure,
 * which carries the type of notifications that the consumer is interested in (its events) with the MBS session and the address
 * that the notifications go to.
 * Basis: TS 29.532 V19.3.0 clause 5.3.2.6.2: “1. The NF Service Consumer shall send a POST request to the resource URI representing the "/subscriptions" collection resource in the MB-SMF (/mbs-sessions/subscriptions). The request body shall include the data indicating the type of notifications that the NF Service Consumer is interested in receiving. The content of the POST request (StatusSubscribeReqData data structure, see clause 6.2.6.2.7) shall contain:”
 */
static bool test_d6282331577c_status_subscribe_is_a_post_of_its_data_on_the_subscriptions_collection(unit_test_ctx *ctx)
{
    _priv_mbs_session_t *session = __new_session(MBS_SERVICE_TYPE_MULTICAST);
    _priv_mbs_status_subscription_t *subsc = __new_subscription(MBS_SESSION_EVENT_MBS_REL_TMGI_EXPIRY | MBS_SESSION_EVENT_BROADCAST_DELIVERY_STATUS,
                                                                "http://127.0.0.1:7777/n/3");
    ogs_sbi_request_t *req;
    char path[128];
    cJSON *body;
    const cJSON *subscription, *events;
    const char *content_type;

    /* a subscription that already has an identifier is still created on the collection, not addressed as an individual resource */
    session->id = ogs_strdup("session-9");
    subsc->id = ogs_strdup("subscription-4");

    req = _nmbsmf_mbs_session_build_status_subscription_create((void*)session, (void*)subsc);
    UT_PTR_NOT_NULL(req);
    UT_STR_EQUAL(req->h.method, OGS_SBI_HTTP_METHOD_POST);
    UT_PTR_NOT_NULL(req->h.resource.component[0]);
    UT_PTR_NOT_NULL(req->h.resource.component[1]);
    UT_STR_NULL(req->h.resource.component[2]);
    snprintf(path, sizeof(path), "/%s/%s", req->h.resource.component[0], req->h.resource.component[1]);
    UT_STR_EQUAL(path, "/mbs-sessions/subscriptions");
    content_type = req->http.headers ? ogs_sbi_header_get(req->http.headers, OGS_SBI_CONTENT_TYPE) : NULL;
    UT_PTR_NOT_NULL(content_type);
    UT_STR_EQUAL(content_type, "application/" "json");
    body = __body_of(req);
    UT_PTR_NOT_NULL(body);

    /* the body is a StatusSubscribeReqData: the subscription, with the events, the MBS session and the notification address */
    subscription = __get(body, "subscription");
    UT_BOOL_TRUE(cJSON_IsObject(subscription));
    events = __get(subscription, "eventList");
    UT_BOOL_TRUE(cJSON_IsArray(events));
    UT_INT_EQUAL(cJSON_GetArraySize((cJSON*)events), 2);
    UT_BOOL_TRUE(__is_string(__get(cJSON_GetArrayItem((cJSON*)events, 0), "eventType"), "MBS_REL_TMGI_EXPIRY"));
    UT_BOOL_TRUE(__is_string(__get(cJSON_GetArrayItem((cJSON*)events, 1), "eventType"), "BROADCAST_DELIVERY_STATUS"));
    UT_PTR_NOT_NULL(__get(__get(subscription, "mbsSessionId"), "ssm"));
    UT_BOOL_TRUE(__is_string(__get(subscription, "notifyUri"), "http://127.0.0.1:7777/n/3"));
    UT_STATUS_SUBSCRIBE_VALID(body);
    cJSON_Delete(body);

    ogs_free(subsc->id);
    subsc->id = NULL;
    __free_subscription(subsc);
    __delete_session(session);
    return true;
}

/*
 * Case 94e6df5a1197: the update of a broadcast MBS session by the AF is a PATCH of the individual session that changes its MBS
 * service area and its service requirements: a media component that is added, one that is removed and the 5QI of one that
 * is kept are changes of the MBS service information, and a cell that is added is a change of the service area.
 * Basis: TS 23.247 V19.3.0 clause 7.3.3: “The MBS Session Update for broadcast is used by the AF to update the broadcast area or service requirements of the MBS Session which may lead to addition of new MBS QoS Flow(s), removal of existing MBS QoS Flow(s) or update of existing MBS QoS Flow(s).”
 */
static bool test_94e6df5a1197_broadcast_update_changes_area_and_service_requirements(unit_test_ctx *ctx)
{
    _priv_mbs_session_t *session = __new_session(MBS_SERVICE_TYPE_BROADCAST);
    cJSON *patch;
    ogs_sbi_request_t *req;
    bool area = false, added = false, removed = false, qos = false;
    const cJSON *item;

    session->id = ogs_strdup("session-9");
    session->session.tmgi_req = true;
    session->session.mbs_service_area = __new_service_area(true, false);
    session->session.mbs_service_info = mb_smf_sc_mbs_service_info_new();
    mb_smf_sc_mbs_service_info_set_mbs_media_comp(session->session.mbs_service_info, __new_media_comp(1, false, true));
    mb_smf_sc_mbs_service_info_set_mbs_media_comp(session->session.mbs_service_info, __new_media_comp(2, false, true));
    _mbs_session_public_copy(&session->previous_session, &session->session);

    /* the area gains a TAI, component 2 is dropped, component 3 added, the 5QI of component 1 changed */
    ogs_list_add(&session->session.mbs_service_area->tais, mb_smf_sc_tai_new(262, 3, 0x000301, NULL));
    {
        mb_smf_sc_mbs_media_comp_t *comp = ogs_hash_get(session->session.mbs_service_info->mbs_media_comps,
                                                         &(int){2}, sizeof(int));

        UT_PTR_NOT_NULL(comp);
        ogs_hash_set(session->session.mbs_service_info->mbs_media_comps, &comp->id, sizeof(comp->id), NULL);
        mb_smf_sc_mbs_media_comp_delete(comp);
        comp = ogs_hash_get(session->session.mbs_service_info->mbs_media_comps, &(int){1}, sizeof(int));
        UT_PTR_NOT_NULL(comp);
        comp->mbs_qos_req->five_qi = 10;
    }
    mb_smf_sc_mbs_service_info_set_mbs_media_comp(session->session.mbs_service_info, __new_media_comp(3, false, true));

    req = _nmbsmf_mbs_session_build_update((void*)session, NULL);
    UT_PTR_NOT_NULL(req);
    UT_STR_EQUAL(req->h.method, OGS_SBI_HTTP_METHOD_PATCH);
    UT_STR_EQUAL(req->h.resource.component[0], OGS_SBI_RESOURCE_NAME_MBS_SESSIONS);
    UT_STR_EQUAL(req->h.resource.component[1], "session-9");
    UT_STR_NULL(req->h.resource.component[2]);
    patch = req->http.content ? cJSON_Parse(req->http.content) : NULL;
    ogs_sbi_request_free(req);
    UT_PTR_NOT_NULL(patch);
    UT_BOOL_TRUE(cJSON_IsArray(patch));
    cJSON_ArrayForEach(item, patch) {
        const char *op = __get(item, "op") ? __get(item, "op")->valuestring : "";
        const char *path = __get(item, "path") ? __get(item, "path")->valuestring : "";

        if (!strncmp(path, "/mbsServiceArea", 15)) area = true;
        if (!strcmp(op, "add") && !strcmp(path, "/mbsServInfo/mbsMediaComps/3")) added = true;
        if (!strcmp(op, "remove") && !strcmp(path, "/mbsServInfo/mbsMediaComps/2")) removed = true;
        if (!strcmp(op, "replace") && !strcmp(path, "/mbsServInfo/mbsMediaComps/1/mbsQoSReq/5qi")) qos = true;
    }
    UT_SCHEMA_VALID("29.571", "19.8.0", "TS29571_CommonData.yaml", "PatchItem", cJSON_GetArrayItem(patch, 0));
    cJSON_Delete(patch);
    UT_BOOL_TRUE(area);
    UT_BOOL_TRUE(added);
    UT_BOOL_TRUE(removed);
    UT_BOOL_TRUE(qos);

    __delete_session(session);
    return true;
}

/**** registration ****/

static const unit_test_t _tests[] = {
    { .name = "nmbsmf-mbs-session request [050b5722b7e1]: the S-NSSAI is the attribute snssai",
      .fn = test_050b5722b7e1_snssai },
    { .name = "nmbsmf-mbs-session request [3e3d4e805db8]: the DNN is the attribute dnn",
      .fn = test_3e3d4e805db8_dnn },
    { .name = "nmbsmf-mbs-session request [315f7e412a12 a0e9b2859b52]: the start and the termination time are DateTime attributes",
      .fn = test_315f7e412a12_a0e9b2859b52_start_and_termination_time },
    { .name = "nmbsmf-mbs-session request [0958eac8a055]: the activity status is the attribute activityStatus",
      .fn = test_0958eac8a055_activity_status },
    { .name = "nmbsmf-mbs-session request [163a4775cdba]: a request for an ingress transport address is ingressTunAddrReq true",
      .fn = test_163a4775cdba_ingress_tun_addr_req },
    { .name = "nmbsmf-mbs-session request [3dddc0a9347a]: a location dependent session sends locationDependent true",
      .fn = test_3dddc0a9347a_location_dependent },
    { .name = "nmbsmf-mbs-session request [538aaa0cc990]: the SSM that the identifier does not carry is the attribute ssm",
      .fn = test_538aaa0cc990_ssm },
    { .name = "nmbsmf-mbs-session request [304559fcb830]: the identifier of the session is the attribute mbsSessionId",
      .fn = test_304559fcb830_mbs_session_id },
    { .name = "nmbsmf-mbs-session request [a8c820ab40d7]: the identifier holds a TMGI or an SSM, never neither",
      .fn = test_a8c820ab40d7_session_id_has_a_tmgi_or_an_ssm },
    { .name = "nmbsmf-mbs-session request [2f9e289a9ef7]: the TMGI of the identifier is a Tmgi",
      .fn = test_2f9e289a9ef7_tmgi },
    { .name = "nmbsmf-mbs-session request [5ace58fcd774]: the MBS service area is the attribute mbsServiceArea",
      .fn = test_5ace58fcd774_mbs_service_area },
    { .name = "nmbsmf-mbs-session request [8dbcf46398fc e9596548be9e 2f48caf838a1]: the service area is a taiList, an ncgiList or both",
      .fn = test_8dbcf46398fc_e9596548be9e_2f48caf838a1_tai_list_and_ncgi_list },
    { .name = "nmbsmf-mbs-session request [1f68f016cd67]: an external service area is never empty and is not sent over Nmbsmf",
      .fn = test_1f68f016cd67_external_service_area_has_one_of_its_lists },
    { .name = "nmbsmf-mbs-session request [5722e1cb5733 0e5065bf5223]: a subscription of the Create request has no session identifier",
      .fn = test_5722e1cb5733_0e5065bf5223_subscription_within_the_create_request },
    { .name = "nmbsmf-mbs-session request [f36bdc3a9844]: the subscribed events are the array eventList",
      .fn = test_f36bdc3a9844_event_list },
    { .name = "nmbsmf-mbs-session request [0c8359643b03 5c9da18e181c 5f70f7aabdb9]: notifyUri, notifyCorrelationId and nfcInstanceId of a subscription",
      .fn = test_0c8359643b03_5c9da18e181c_5f70f7aabdb9_notify_uri_correlation_id_and_instance_id },
    { .name = "nmbsmf-mbs-session request [1e931fc42429]: the expiry time of a subscription is the DateTime of that instant",
      .fn = test_1e931fc42429_expiry_time },
    { .name = "nmbsmf-mbs-session request [b0b307b39615 0d05377119c1 38656187d466]: the service information holds a map of media components",
      .fn = test_b0b307b39615_0d05377119c1_38656187d466_service_info_and_its_media_components },
    { .name = "nmbsmf-mbs-session request [67007136a44a 81e83cba61ca]: afAppId and mbsSdfResPrio of the service information",
      .fn = test_67007136a44a_81e83cba61ca_af_app_id_and_sdf_reservation_priority },
    { .name = "nmbsmf-mbs-session request [1f7afccc9f8c dad418f02b9c 8527b710425a]: flow descriptions and one of media information and QoS requirements",
      .fn = test_1f7afccc9f8c_dad418f02b9c_8527b710425a_flow_descriptions_media_info_or_qos_req },
    { .name = "nmbsmf-mbs-session request [456655698604 76c072b6bee3 9850031d16f5 e23f260cf044]: the media information of a component",
      .fn = test_456655698604_76c072b6bee3_9850031d16f5_e23f260cf044_media_info },
    { .name = "nmbsmf-mbs-session request [c422eb357c25 99f5808a5f33]: the 5QI and the ARP of the QoS requirements",
      .fn = test_c422eb357c25_99f5808a5f33_qos_req_5qi_and_arp },
    { .name = "nmbsmf-mbs-session request [3c6df434c9e3]: the FSA IDs are strings of six hexadecimal digits",
      .fn = test_3c6df434c9e3_fsa_ids_are_hexadecimal },
    { .name = "nmbsmf-mbs-session request [6eac65be86b1]: the description of the session that the AF gives is carried by the Create request",
      .fn = test_6eac65be86b1_the_description_of_the_session_is_carried },
    { .name = "nmbsmf-mbs-session request [5340e0a40961]: the creation of a multicast session gives its state and its start time",
      .fn = test_5340e0a40961_multicast_creation_gives_state_and_start },
    { .name = "nmbsmf-mbs-session request [62315b7b37f5 ffafaa457ff5]: a subscription is created with a POST and updated with a PATCH",
      .fn = test_62315b7b37f5_ffafaa457ff5_subscription_is_posted_and_patched },
    { .name = "nmbsmf-mbs-session request [d6282331577c]: the StatusSubscribe request is a POST of StatusSubscribeReqData on the subscriptions collection",
      .fn = test_d6282331577c_status_subscribe_is_a_post_of_its_data_on_the_subscriptions_collection },
    { .name = "nmbsmf-mbs-session request [94e6df5a1197]: the update of a broadcast session changes its area and its service requirements",
      .fn = test_94e6df5a1197_broadcast_update_changes_area_and_service_requirements }
};

__attribute__ ((constructor))
static void _init_session_request_attributes_tests()
{
    size_t i;

    for (i = 0; i < sizeof(_tests)/sizeof(_tests[0]); i++) register_unit_test(&_tests[i]);
}

/* vim:ts=8:sts=4:sw=4:expandtab:
 */
