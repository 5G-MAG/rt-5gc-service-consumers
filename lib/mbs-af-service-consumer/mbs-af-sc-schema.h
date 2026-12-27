#ifndef MBS_AF_SC_SCHEMA_H
#define MBS_AF_SC_SCHEMA_H
/*
 * License: 5G-MAG Public License (v1.0)
 *
 * For full license terms please see the LICENSE file distributed with this
 * program. If this file is missing then the license can be retrieved from
 * https://drive.google.com/file/d/1cinCiA778IErENZ3JN52VFW-1ffHpx7Z/view
 *
 * The data model of the NEF and PCF APIs that an AF consumes, as tables generated from the OpenAPI files of the
 * 3GPP specifications (see gen/gen-schemas.py), and the check of a JSON value against such a table.
 */

#include <stdbool.h>
#include <stddef.h>

#include "openapi/external/cJSON.h"

#if defined(BUILD_MBS_AF_SC_LIB) && defined(__GNUC__) && __GNUC__ >= 4
#define MBS_AF_SC_SCHEMA_API __attribute__ ((visibility ("default")))
#else
#define MBS_AF_SC_SCHEMA_API
#endif

#ifdef __cplusplus
extern "C" {
#endif

typedef enum mbs_af_sc_kind_e {
    MBS_AF_SC_KIND_ANY = 0,
    MBS_AF_SC_KIND_STRING,
    MBS_AF_SC_KIND_INTEGER,
    MBS_AF_SC_KIND_NUMBER,
    MBS_AF_SC_KIND_BOOLEAN,
    MBS_AF_SC_KIND_OBJECT,
    MBS_AF_SC_KIND_ARRAY,
    MBS_AF_SC_KIND_MAP,
    MBS_AF_SC_KIND_ALT
} mbs_af_sc_kind_t;

typedef struct mbs_af_sc_node_s mbs_af_sc_node_t;

typedef struct mbs_af_sc_prop_s {
    const char *name;
    const mbs_af_sc_node_t *node;
    bool required;
    bool read_only;     /* readOnly in the OpenAPI file: a request does not carry it */
    bool write_only;    /* writeOnly in the OpenAPI file: a response does not carry it */
} mbs_af_sc_prop_t;

/* A group of attribute names of which all are present (used for oneOf and anyOf constraints of an object) */
typedef struct mbs_af_sc_req_group_s {
    const char *const *names;
} mbs_af_sc_req_group_t;

struct mbs_af_sc_node_s {
    const char *name;                       /* where the node comes from, for the diagnostics */
    mbs_af_sc_kind_t kind;
    bool nullable;
    const char *const *enum_values;         /* NULL terminated, for strings */
    const char *pattern;                    /* POSIX extended regular expression, for strings */
    int min_length;                         /* strings: 0 if not limited */
    int max_length;                         /* strings: 0 if not limited */
    int min_items;                          /* arrays: minItems, maps and objects: minProperties */
    int max_items;                          /* 0 if not limited */
    bool has_min;
    bool has_max;
    double minimum;
    double maximum;
    const mbs_af_sc_prop_t *props;          /* objects: terminated by an entry without a name */
    const mbs_af_sc_node_t *items;          /* arrays: the element, maps: the value, objects: additionalProperties */
    const mbs_af_sc_req_group_t *one_of;    /* objects: exactly one group of attributes is present */
    const mbs_af_sc_req_group_t *any_of;    /* objects: at least one group of attributes is present */
    const mbs_af_sc_node_t *const *alts;    /* alternatives, NULL terminated */
    bool alt_exactly_one;                   /* oneOf (true) or anyOf (false) of the alternatives */
};

typedef struct mbs_af_sc_response_s {
    int status;                             /* HTTP status code, 0 for "default", -1 ends the table */
    const char *content_type;
    const mbs_af_sc_node_t *body;
    bool location_required;
} mbs_af_sc_response_t;

typedef struct mbs_af_sc_param_s {
    const char *name;                       /* name of the query parameter, NULL ends the table */
    bool required;
    const mbs_af_sc_node_t *node;           /* the JSON value of a parameter that carries content, NULL: a plain value */
} mbs_af_sc_param_t;

typedef struct mbs_af_sc_op_s {
    int id;
    const char *api;                        /* short name of the API, e.g. MBSSession */
    const char *operation_id;               /* operationId of the OpenAPI file */
    const char *api_name;                   /* first path segment after the apiRoot, e.g. 3gpp-mbs-session */
    const char *api_version;                /* e.g. v1 */
    const char *method;
    const char *path;                       /* relative to the API URI, e.g. /mbs-sessions/{mbsSessionRef} */
    const char *request_content_type;
    const mbs_af_sc_node_t *request_body;
    bool request_body_required;
    const mbs_af_sc_response_t *responses;
    const mbs_af_sc_param_t *query_params;  /* the query parameters of the operation, NULL if it has none */
} mbs_af_sc_op_t;

typedef struct mbs_af_sc_callback_s {
    int id;
    const char *api;
    const char *name;
    const char *operation_id;               /* the operation that carries the notification URI */
    const char *uri_expression;
    const char *method;
    const char *content_type;
    const mbs_af_sc_node_t *body;
    const int *response_codes;              /* terminated by -1, 0 stands for default */
} mbs_af_sc_callback_t;

extern MBS_AF_SC_SCHEMA_API const mbs_af_sc_op_t mbs_af_sc_ops[];
extern MBS_AF_SC_SCHEMA_API const mbs_af_sc_callback_t mbs_af_sc_callbacks[];

/*
 * Check a JSON value against a schema node. Returns true if it conforms; otherwise false, and when err is not NULL
 * a text that names the attribute path and the rule that is broken is written to it.
 */
MBS_AF_SC_SCHEMA_API bool mbs_af_sc_schema_check(const mbs_af_sc_node_t *node, const cJSON *json, char *err, size_t err_len);

/*
 * The same check for the body of a request with the media type application/merge-patch+json (RFC 7396): a null value
 * deletes an attribute, so it is accepted anywhere, and no attribute is mandatory.
 */
MBS_AF_SC_SCHEMA_API bool mbs_af_sc_schema_check_merge_patch(const mbs_af_sc_node_t *node, const cJSON *json, char *err, size_t err_len);

#define MBS_AF_SC_CHECK_MERGE_PATCH 0x01u   /* application/merge-patch+json body: null is accepted, nothing is mandatory */
#define MBS_AF_SC_CHECK_STRICT      0x02u   /* requests built by the AF: an attribute that the data type does not define,
                                           or that is read-only, is refused */

MBS_AF_SC_SCHEMA_API bool mbs_af_sc_schema_check_flags(const mbs_af_sc_node_t *node, const cJSON *json, unsigned flags, char *err, size_t err_len);

#ifdef __cplusplus
}
#endif

/* vim:ts=8:sts=4:sw=4:expandtab:
 */

#endif /* MBS_AF_SC_SCHEMA_H */
