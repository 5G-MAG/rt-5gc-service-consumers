/*
 * License: 5G-MAG Public License (v1.0)
 *
 * For full license terms please see the LICENSE file distributed with this
 * program. If this file is missing then the license can be retrieved from
 * https://drive.google.com/file/d/1cinCiA778IErENZ3JN52VFW-1ffHpx7Z/view
 */

#include <stdio.h>
#include <string.h>
#include <strings.h>

#include "ogs-core.h"
#include "ogs-sbi.h"

#include "mbs-af-service-consumer.h"
#include "mbs-af-sc-rules.h"

#define MERGE_PATCH_TYPE "application/merge-patch+json"

static void set_err(char *err, size_t err_len, const char *fmt, const char *a, const char *b)
{
    if (err && err_len) snprintf(err, err_len, fmt, a ? a : "", b ? b : "");
}

static const char *header_get(ogs_hash_t *headers, const char *name)
{
    ogs_hash_index_t *hi;

    if (!headers) return NULL;
    for (hi = ogs_hash_first(headers); hi; hi = ogs_hash_next(hi)) {
        if (!strcasecmp(ogs_hash_this_key(hi), name)) return ogs_hash_this_val(hi);
    }
    return NULL;
}

/* true if the media type of a Content-Type header value is the given one (parameters are not part of it) */
static bool media_type_is(const char *header_value, const char *media_type)
{
    size_t len = strlen(media_type);

    if (!header_value) return false;
    while (*header_value == ' ' || *header_value == '\t') header_value++;
    if (strncasecmp(header_value, media_type, len)) return false;
    header_value += len;
    while (*header_value == ' ' || *header_value == '\t') header_value++;
    return *header_value == '\0' || *header_value == ';';
}

const mbs_af_sc_op_t *mbs_af_sc_op_get(mbs_af_sc_op_id_t id)
{
    if ((int)id < 0 || (int)id >= (int)MBS_AF_SC_OP_COUNT) return NULL;
    return &mbs_af_sc_ops[id];
}

const mbs_af_sc_op_t *mbs_af_sc_op_find(const char *api, const char *operation_id)
{
    int i;

    if (!api || !operation_id) return NULL;
    for (i = 0; i < (int)MBS_AF_SC_OP_COUNT; i++) {
        if (!strcmp(mbs_af_sc_ops[i].api, api) && !strcmp(mbs_af_sc_ops[i].operation_id, operation_id)) {
            return &mbs_af_sc_ops[i];
        }
    }
    return NULL;
}

const mbs_af_sc_callback_t *mbs_af_sc_callback_get(mbs_af_sc_cb_id_t id)
{
    if ((int)id < 0 || (int)id >= (int)MBS_AF_SC_CB_COUNT) return NULL;
    return &mbs_af_sc_callbacks[id];
}

static char *api_collection_uri(const mbs_af_sc_op_t *op, const char *api_root)
{
    size_t root_len = strlen(api_root);

    while (root_len > 0 && api_root[root_len - 1] == '/') root_len--;
    return ogs_msprintf("%.*s/%s/%s%s", (int)root_len, api_root, op->api_name, op->api_version, op->path);
}

char *mbs_af_sc_resource_uri(mbs_af_sc_op_id_t creating_op, const char *api_root, const char *resource_id)
{
    const mbs_af_sc_op_t *op = mbs_af_sc_op_get(creating_op);
    char *collection, *uri;

    if (!op || !api_root || !resource_id || !*resource_id || strchr(op->path, '{')) return NULL;
    collection = api_collection_uri(op, api_root);
    uri = ogs_msprintf("%s/%s", collection, resource_id);
    ogs_free(collection);
    return uri;
}

/* The value of a query parameter, percent-encoded: all but the unreserved characters of IETF RFC 3986 */
static char *query_value_encode(const char *text)
{
    static const char hex[] = "0123456789ABCDEF";
    char *out = ogs_malloc(strlen(text) * 3 + 1), *o = out;
    const unsigned char *t;

    if (!out) return NULL;
    for (t = (const unsigned char*)text; *t; t++) {
        if ((*t >= 'A' && *t <= 'Z') || (*t >= 'a' && *t <= 'z') || (*t >= '0' && *t <= '9') ||
            *t == '-' || *t == '.' || *t == '_' || *t == '~') {
            *o++ = (char)*t;
        } else {
            *o++ = '%';
            *o++ = hex[*t >> 4];
            *o++ = hex[*t & 15];
        }
    }
    *o = '\0';
    return out;
}

/* The query string of the request (without the question mark, NULL if there is none), from the parameters given */
static bool query_string_build(const mbs_af_sc_op_t *op, const cJSON *query, char **out, char *err, size_t err_len)
{
    const mbs_af_sc_param_t *p;
    const cJSON *item;
    char check_err[MBS_AF_SC_ERR_LEN];
    char *q = NULL;

    *out = NULL;
    if (query && !cJSON_IsObject(query)) {
        set_err(err, err_len, "%s: the query parameters are not an object%s", op->operation_id, NULL);
        return false;
    }
    cJSON_ArrayForEach(item, query) {
        for (p = op->query_params; p && p->name; p++) {
            if (item->string && !strcmp(p->name, item->string)) break;
        }
        if (!p || !p->name) {
            set_err(err, err_len, "%s: the operation has no query parameter %s", op->operation_id, item->string);
            return false;
        }
    }
    for (p = op->query_params; p && p->name; p++) {
        const cJSON *value = query ? cJSON_GetObjectItemCaseSensitive((cJSON*)query, p->name) : NULL;
        char *text, *enc, *joined;

        if (!value) {
            if (p->required) {
                set_err(err, err_len, "%s: the query parameter %s is mandatory", op->operation_id, p->name);
                if (q) ogs_free(q);
                return false;
            }
            continue;
        }
        if (p->node && !mbs_af_sc_schema_check_flags(p->node, value, MBS_AF_SC_CHECK_STRICT, check_err, sizeof(check_err))) {
            if (err && err_len) snprintf(err, err_len, "%s: the query parameter %s: %s", op->operation_id, p->name, check_err);
            if (q) ogs_free(q);
            return false;
        }
        /* a parameter that carries content is the JSON text of its value, the other ones are plain */
        if (!p->node && cJSON_IsString(value)) text = ogs_strdup(value->valuestring);
        else text = cJSON_PrintUnformatted((cJSON*)value);
        enc = text ? query_value_encode(text) : NULL;
        if (text) {
            if (p->node) cJSON_free(text);
            else ogs_free(text);
        }
        if (!enc) {
            if (q) ogs_free(q);
            return false;
        }
        joined = ogs_msprintf("%s%s%s=%s", q ? q : "", q ? "&" : "", p->name, enc);
        ogs_free(enc);
        if (q) ogs_free(q);
        q = joined;
    }
    *out = q;
    return true;
}

ogs_sbi_request_t *mbs_af_sc_request_build(mbs_af_sc_op_id_t id, const char *target, const cJSON *body,
                                           char *err, size_t err_len)
{
    return mbs_af_sc_request_build_query(id, target, body, NULL, err, err_len);
}

ogs_sbi_request_t *mbs_af_sc_request_build_query(mbs_af_sc_op_id_t id, const char *target, const cJSON *body,
                                                 const cJSON *query, char *err, size_t err_len)
{
    const mbs_af_sc_op_t *op = mbs_af_sc_op_get(id);
    ogs_sbi_message_t msg;
    ogs_sbi_request_t *req;
    char *uri = NULL;
    char *query_string = NULL;
    char *content = NULL;
    char check_err[MBS_AF_SC_ERR_LEN];
    bool is_resource;

    if (err && err_len) err[0] = '\0';
    if (!op) {
        set_err(err, err_len, "unknown operation%s%s", NULL, NULL);
        return NULL;
    }
    if (!target || !*target) {
        set_err(err, err_len, "%s: no target URI given%s", op->operation_id, NULL);
        return NULL;
    }

    if (op->request_body) {
        if (!body) {
            if (op->request_body_required) {
                set_err(err, err_len, "%s: the request body is mandatory%s", op->operation_id, NULL);
                return NULL;
            }
        } else {
            bool ok;
            unsigned flags = MBS_AF_SC_CHECK_STRICT;
            if (op->request_content_type && !strcmp(op->request_content_type, MERGE_PATCH_TYPE)) {
                flags |= MBS_AF_SC_CHECK_MERGE_PATCH;
            }
            ok = mbs_af_sc_schema_check_flags(op->request_body, body, flags, check_err, sizeof(check_err));
            if (!ok) {
                set_err(err, err_len, "%s: %s", op->operation_id, check_err);
                return NULL;
            }
        }
    } else if (body) {
        set_err(err, err_len, "%s: the operation has no request body%s", op->operation_id, NULL);
        return NULL;
    }
    if (!_mbs_af_sc_rules_check_request(op, body, check_err, sizeof(check_err))) {
        set_err(err, err_len, "%s: %s", op->operation_id, check_err);
        return NULL;
    }

    if (!query_string_build(op, query, &query_string, err, err_len)) return NULL;

    is_resource = strchr(op->path, '{') != NULL;
    if (is_resource) {
        if (strncmp(target, "http://", 7) && strncmp(target, "https://", 8)) {
            set_err(err, err_len, "%s: the target is not the URI of the resource%s", op->operation_id, NULL);
            return NULL;
        }
        uri = ogs_strdup(target);
    } else {
        uri = api_collection_uri(op, target);
    }
    if (uri && query_string) {
        char *with_query = ogs_msprintf("%s?%s", uri, query_string);

        ogs_free(uri);
        uri = with_query;
    }
    if (query_string) ogs_free(query_string);
    if (!uri) return NULL;

    memset(&msg, 0, sizeof(msg));
    msg.h.method = (char*)op->method;
    msg.h.uri = uri;
    req = ogs_sbi_build_request(&msg);
    ogs_free(uri);
    if (!req) {
        set_err(err, err_len, "%s: the request cannot be built%s", op->operation_id, NULL);
        return NULL;
    }

    if (body && op->request_body) {
        content = cJSON_PrintUnformatted((cJSON*)body);
        if (!content) {
            ogs_sbi_request_free(req);
            set_err(err, err_len, "%s: the body cannot be encoded%s", op->operation_id, NULL);
            return NULL;
        }
        req->http.content = content;
        req->http.content_length = strlen(content);
        ogs_sbi_header_set(req->http.headers, OGS_SBI_CONTENT_TYPE, op->request_content_type);
    }
    return req;
}

bool mbs_af_sc_request_set_bearer(ogs_sbi_request_t *request, const char *access_token)
{
    char *value;

    if (!request || !access_token || !*access_token) return false;
    value = ogs_msprintf("Bearer %s", access_token);
    if (!value) return false;
    ogs_sbi_header_set(request->http.headers, "Authorization", value);
    ogs_free(value);
    return true;
}

/* ------------------------------------------------------------------------------------------------------------- */

static void result_set_string(char **dest, const cJSON *obj, const char *name)
{
    const cJSON *item = cJSON_GetObjectItemCaseSensitive((cJSON*)obj, name);

    if (cJSON_IsString(item) && item->valuestring) *dest = ogs_strdup(item->valuestring);
}

void mbs_af_sc_result_free(mbs_af_sc_result_t *result)
{
    if (!result) return;
    if (result->location) ogs_free(result->location);
    if (result->resource_id) ogs_free(result->resource_id);
    if (result->redirect_uri) ogs_free(result->redirect_uri);
    if (result->cause) ogs_free(result->cause);
    if (result->detail) ogs_free(result->detail);
    if (result->body) cJSON_Delete(result->body);
    ogs_free(result);
}

static const mbs_af_sc_response_t *find_response(const mbs_af_sc_op_t *op, int status)
{
    const mbs_af_sc_response_t *r, *def = NULL;

    for (r = op->responses; r->status >= 0; r++) {
        if (r->status == status) return r;
        if (r->status == 0) def = r;
    }
    return def;
}

char *mbs_af_sc_session_subscription_uri(const char *session_uri, const char *subscription_id)
{
    size_t n;

    if (!session_uri || !*session_uri || !subscription_id || !*subscription_id) return NULL;
    n = strlen(session_uri);
    while (n > 0 && session_uri[n - 1] == '/') n--;
    /* The AF builds the URI of the subscription made with the session from the URI of the session. */
    /* Basis: 3GPP TS 29.522 V19.7.0, clause 4.4.29.3.2. */
    return ogs_msprintf("%.*s/subscriptions/%s", (int)n, session_uri, subscription_id);
}

char *mbs_af_sc_map_new_key(const cJSON *map, const char *prefix)
{
    char key[128];
    int n, last;

    if (!prefix) prefix = "";
    last = cJSON_IsObject(map) ? cJSON_GetArraySize((cJSON*)map) : 0;
    /* A new Distribution Session has a key that no other one of the parent session has. */
    /* Basis: 3GPP TS 29.580 V19.6.0, clause 5.3.2.4.2. */
    for (n = 1; n <= last + 1; n++) {
        snprintf(key, sizeof(key), "%.100s%d", prefix, n);
        if (!cJSON_IsObject(map) || !cJSON_GetObjectItemCaseSensitive((cJSON*)map, key)) return ogs_strdup(key);
    }
    return NULL;
}

mbs_af_sc_result_t *mbs_af_sc_response_handle(mbs_af_sc_op_id_t id, const cJSON *request_body,
                                              const ogs_sbi_response_t *response)
{
    const mbs_af_sc_op_t *op = mbs_af_sc_op_get(id);
    const mbs_af_sc_response_t *rd;
    mbs_af_sc_result_t *res;
    const char *location, *ctype;
    cJSON *json = NULL;
    bool is_success;
    char check_err[MBS_AF_SC_ERR_LEN];

    if (!op || !response) return NULL;

    res = ogs_calloc(1, sizeof(*res));
    if (!res) return NULL;
    res->status = response->status;
    is_success = response->status >= 200 && response->status < 300;

    location = header_get(response->http.headers, OGS_SBI_LOCATION);
    ctype = header_get(response->http.headers, OGS_SBI_CONTENT_TYPE);
    if (location) res->location = ogs_strdup(location);
    rd = find_response(op, response->status);
    /* the default response of the API describes the errors: a successful status that is not listed is not one */
    if (is_success && rd && rd->status == 0) rd = NULL;

    if (response->http.content && response->http.content_length > 0) {
        json = cJSON_Parse(response->http.content);
        if (!json) {
            snprintf(res->error, sizeof(res->error), "%s: the response body is not JSON", op->operation_id);
        } else if (!is_success) {
            /* an error response carries a ProblemDetails, possibly with more attributes (an application error) */
            res->problem = true;
            result_set_string(&res->cause, json, "cause");
            result_set_string(&res->detail, json, "detail");
        } else if (rd && rd->body && !mbs_af_sc_schema_check(rd->body, json, check_err, sizeof(check_err))) {
            snprintf(res->error, sizeof(res->error), "%s: %.300s", op->operation_id, check_err);
        }
        if (json && !res->error[0]) {
            res->body = json;
            json = NULL;
        }
        if (json) cJSON_Delete(json);
    }
    (void)ctype;

    if (response->status == 307 || response->status == 308) {
        res->redirect = true;
        res->problem = false;
        if (res->location) res->redirect_uri = ogs_strdup(res->location);
        else snprintf(res->error, sizeof(res->error), "%s: a redirection without a Location header", op->operation_id);
    }

    if (is_success && !res->error[0]) {
        if (!rd) {
            snprintf(res->error, sizeof(res->error), "%s: status %d is not one of the successful responses",
                     op->operation_id, response->status);
        } else if (rd->body && !res->body) {
            snprintf(res->error, sizeof(res->error), "%s: the %d response has no body", op->operation_id,
                     response->status);
        } else if (rd->location_required && !res->location) {
            snprintf(res->error, sizeof(res->error), "%s: the %d response has no Location header", op->operation_id,
                     response->status);
        }
    }

    if (is_success && res->location && response->status == 201) {
        const char *last = strrchr(res->location, '/');
        if (last && last[1]) res->resource_id = ogs_strdup(last + 1);
    }

    if (is_success && !res->error[0]) _mbs_af_sc_rules_check_response(op, request_body, res);

    res->success = is_success && !res->error[0];
    return res;
}

/* ------------------------------------------------------------------------------------------------------------- */

static ogs_sbi_response_t *notification_error(int status, const char *title, const char *detail, const char *cause)
{
    ogs_sbi_response_t *rsp = ogs_sbi_response_new();
    cJSON *pd;
    char *content;

    if (!rsp) return NULL;
    rsp->status = status;
    pd = cJSON_CreateObject();
    cJSON_AddStringToObject(pd, "title", title);
    cJSON_AddNumberToObject(pd, "status", status);
    cJSON_AddStringToObject(pd, "detail", detail);
    if (cause) cJSON_AddStringToObject(pd, "cause", cause);
    content = cJSON_PrintUnformatted(pd);
    cJSON_Delete(pd);
    if (content) {
        rsp->http.content = content;
        rsp->http.content_length = strlen(content);
        ogs_sbi_header_set(rsp->http.headers, OGS_SBI_CONTENT_TYPE, OGS_SBI_CONTENT_PROBLEM_TYPE);
    }
    return rsp;
}

ogs_sbi_response_t *mbs_af_sc_notification_receive(mbs_af_sc_cb_id_t id, const ogs_sbi_request_t *request,
                                                   cJSON **body)
{
    const mbs_af_sc_callback_t *cb = mbs_af_sc_callback_get(id);
    ogs_sbi_response_t *rsp;
    cJSON *json;
    char check_err[MBS_AF_SC_ERR_LEN];
    const int *code;
    int ok_status = 204;

    if (body) *body = NULL;
    if (!cb || !request) return NULL;

    if (!request->h.method || strcmp(request->h.method, cb->method)) {
        return notification_error(405, "Method Not Allowed", "the notification is a POST request", NULL);
    }
    if (!media_type_is(header_get(request->http.headers, OGS_SBI_CONTENT_TYPE), cb->content_type)) {
        return notification_error(415, "Unsupported Media Type", "the notification is application/json",
                                  "UNSUPPORTED_MEDIA_TYPE");
    }
    json = request->http.content ? cJSON_Parse(request->http.content) : NULL;
    if (!json) {
        return notification_error(400, "Bad Request", "the notification body is not JSON", "INVALID_MSG_FORMAT");
    }
    if (cb->body && !mbs_af_sc_schema_check(cb->body, json, check_err, sizeof(check_err))) {
        cJSON_Delete(json);
        return notification_error(400, "Bad Request", check_err, "INVALID_MSG_FORMAT");
    }
    if (!_mbs_af_sc_rules_check_notification(cb, json, check_err, sizeof(check_err))) {
        cJSON_Delete(json);
        return notification_error(400, "Bad Request", check_err, "INVALID_MSG_FORMAT");
    }

    for (code = cb->response_codes; *code >= 0; code++) {
        if (*code >= 200 && *code < 300) {
            ok_status = *code;
            break;
        }
    }
    rsp = ogs_sbi_response_new();
    if (!rsp) {
        cJSON_Delete(json);
        return NULL;
    }
    rsp->status = ok_status;
    if (body) *body = json;
    else cJSON_Delete(json);
    return rsp;
}

/* vim:ts=8:sts=4:sw=4:expandtab:
 */
