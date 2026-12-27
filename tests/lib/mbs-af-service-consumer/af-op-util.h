#ifndef _MBS_AF_SC_OP_UTIL_H_
#define _MBS_AF_SC_OP_UTIL_H_
/*
 * License: 5G-MAG Public License (v1.0)
 *
 * For full license terms please see the LICENSE file distributed with this
 * program. If this file is missing then the license can be retrieved from
 * https://drive.google.com/file/d/1cinCiA778IErENZ3JN52VFW-1ffHpx7Z/view
 *
 * One operation of a northbound API of the NEF as the tables of its clause give it: the method, the resource, the
 * request body, the successful responses, the redirections. The AF side of it is run against the library: the request
 * that is built, and the responses that are taken apart.
 */
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "af-test-util.h"
#include "unit-test.h"

#define TMGI "{\"mbsServiceId\":\"000001\",\"plmnId\":{\"mcc\":\"262\",\"mnc\":\"01\"}}"
#define TAI_AREA "{\"taiList\":[{\"plmnId\":{\"mcc\":\"262\",\"mnc\":\"01\"},\"tac\":\"000001\"}]}"

typedef struct op_case_s {
    mbs_af_sc_op_id_t op;
    const char *method;
    const char *path;          /* the path template of the resource below the API root */
    const char *req_ctype;     /* media type of the request body (NULL if the operation has none) */
    const char *req_body;      /* a request body of the operation (NULL if the operation has none) */
    int ok_status;             /* the successful response with a body, or without one if ok_body is NULL */
    const char *ok_body;
    int alt_status;            /* another successful response, without a body (0: none) */
    bool created;              /* the successful response is a 201 with the Location of the new resource */
    bool redirects;            /* the tables list 307 and 308 for the operation */
} op_case_t;

static void op_case_uris(const mbs_af_sc_op_t *op, char *target, size_t tlen, char *expected, size_t elen)
{
    char path[256];
    const char *p = op->path;
    size_t n = 0;

    /* the identifier of the resource is r1 */
    while (*p && n < sizeof(path) - 4) {
        if (*p == '{') {
            while (*p && *p != '}') p++;
            if (*p) p++;
            path[n++] = 'r';
            path[n++] = '1';
        } else {
            path[n++] = *p++;
        }
    }
    path[n] = '\0';
    snprintf(expected, elen, "%s/%s/%s%s", AF_API_ROOT, op->api_name, op->api_version, path);
    if (strchr(op->path, '{')) snprintf(target, tlen, "%s", expected);
    else snprintf(target, tlen, "%s", AF_API_ROOT);
}

static bool run_op_case(const op_case_t *c)
{
    const mbs_af_sc_op_t *op = mbs_af_sc_op_get(c->op);
    char emsg[MBS_AF_SC_ERR_LEN], target[320], expected[320], location[400];
    cJSON *body, *empty;
    ogs_sbi_request_t *req;
    ogs_sbi_response_t *rsp;
    mbs_af_sc_result_t *res;
    bool is_resource;

    UT_PTR_NOT_NULL(op);
    UT_STR_EQUAL(op->method, c->method);
    UT_STR_EQUAL(op->path, c->path);
    op_case_uris(op, target, sizeof(target), expected, sizeof(expected));
    is_resource = strchr(op->path, '{') != NULL;
    body = c->req_body ? cJSON_Parse(c->req_body) : NULL;
    if (c->req_body) UT_PTR_NOT_NULL(body);

    /* the request */
    req = mbs_af_sc_request_build(c->op, target, body, emsg, sizeof(emsg));
    if (!req) fprintf(stderr, "request not built: %s\n", emsg);
    UT_PTR_NOT_NULL(req);
    UT_STR_EQUAL(req->h.method, c->method);
    UT_STR_EQUAL(req->h.uri, expected);
    if (body) {
        UT_STR_EQUAL(af_test_header(req->http.headers, "Content-Type"), c->req_ctype);
        UT_PTR_NOT_NULL(req->http.content);
    } else {
        UT_PTR_NULL(req->http.content);
    }
    ogs_sbi_request_free(req);

    /* a mandatory body is not left out, and an operation without a body is not given one */
    if (body) {
        UT_PTR_NULL(mbs_af_sc_request_build(c->op, target, NULL, emsg, sizeof(emsg)));
    } else {
        empty = cJSON_Parse("{}");
        UT_PTR_NULL(mbs_af_sc_request_build(c->op, target, empty, emsg, sizeof(emsg)));
        cJSON_Delete(empty);
    }
    /* an operation on an individual resource is addressed by the URI of the resource */
    if (is_resource) {
        UT_PTR_NULL(mbs_af_sc_request_build(c->op, "nef.example.com", body, emsg, sizeof(emsg)));
    }

    /* the successful response */
    if (c->created) {
        snprintf(location, sizeof(location), "%s/new1", expected);
    } else {
        location[0] = '\0';
    }
    rsp = af_test_response(c->ok_status, c->ok_body ? "application/json" : NULL, c->created ? location : NULL,
                           c->ok_body);
    res = mbs_af_sc_response_handle(c->op, body, rsp);
    UT_PTR_NOT_NULL(res);
    if (!res->success) fprintf(stderr, "response not accepted: %s\n", res->error);
    UT_BOOL_TRUE(res->success);
    UT_INT_EQUAL(res->status, c->ok_status);
    if (c->created) UT_STR_EQUAL(res->resource_id, "new1");
    mbs_af_sc_result_free(res);
    ogs_sbi_response_free(rsp);

    if (c->alt_status) {
        rsp = af_test_response(c->alt_status, NULL, NULL, NULL);
        res = mbs_af_sc_response_handle(c->op, body, rsp);
        UT_PTR_NOT_NULL(res);
        UT_BOOL_TRUE(res->success);
        mbs_af_sc_result_free(res);
        ogs_sbi_response_free(rsp);
    }

    /* the redirections name the other NEF */
    if (c->redirects) {
        int codes[2] = {307, 308}, i;
        for (i = 0; i < 2; i++) {
            rsp = af_test_response(codes[i], NULL, "https://nef2.example.com/3gpp/r1", NULL);
            res = mbs_af_sc_response_handle(c->op, body, rsp);
            UT_PTR_NOT_NULL(res);
            UT_BOOL_FALSE(res->success);
            UT_BOOL_TRUE(res->redirect);
            UT_STR_EQUAL(res->redirect_uri, "https://nef2.example.com/3gpp/r1");
            mbs_af_sc_result_free(res);
            ogs_sbi_response_free(rsp);
        }
    }

    /* a successful status that the table does not list is no success */
    rsp = af_test_response(202, NULL, NULL, NULL);
    res = mbs_af_sc_response_handle(c->op, body, rsp);
    UT_PTR_NOT_NULL(res);
    UT_BOOL_FALSE(res->success);
    mbs_af_sc_result_free(res);
    ogs_sbi_response_free(rsp);

    if (body) cJSON_Delete(body);
    return true;
}

#endif /* _MBS_AF_SC_OP_UTIL_H_ */
