/*
 * http.c — HTTP/1.1 request parser.
 *
 * Returns from htsrv_parse_request:
 *   >0  : offset of body start (header section was complete)
 *    0  : need more bytes
 *   -1  : malformed
 */

#define _POSIX_C_SOURCE 200809L

#include "../include/htsrv.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>   /* strcasecmp */

ssize_t htsrv_parse_request(const char *buf, size_t buflen, htsrv_request_t *req)
{
    /* find "\r\n\r\n" */
    const char *hdr_end = NULL;
    for (size_t i = 0; i + 3 < buflen; i++) {
        if (buf[i] == '\r' && buf[i+1] == '\n' && buf[i+2] == '\r' && buf[i+3] == '\n') {
            hdr_end = buf + i + 4;
            break;
        }
    }
    if (!hdr_end) return 0;
    size_t hdr_len = (size_t)(hdr_end - buf);

    /* parse request line */
    memset(req, 0, sizeof *req);
    const char *line_end = memchr(buf, '\r', hdr_len);
    if (!line_end) return -1;
    size_t line_len = (size_t)(line_end - buf);
    if (line_len >= sizeof req->path) return -1;

    char line[HTSRV_MAX_URI + 64];
    if (line_len + 1 > sizeof line) return -1;
    memcpy(line, buf, line_len);
    line[line_len] = '\0';
    if (sscanf(line, "%15s %1023s %15s", req->method, req->path, req->version) != 3)
        return -1;

    /* parse headers */
    const char *p = buf + line_len + 2;   /* skip CRLF */
    req->n_headers = 0;
    while (p < hdr_end - 2) {
        const char *eol = memchr(p, '\r', (size_t)(hdr_end - 2 - p));
        if (!eol) return -1;
        const char *colon = memchr(p, ':', (size_t)(eol - p));
        if (!colon) return -1;
        if (req->n_headers >= HTSRV_MAX_HEADERS) return -1;
        size_t nlen = (size_t)(colon - p);
        const char *vstart = colon + 1;
        while (vstart < eol && (*vstart == ' ' || *vstart == '\t')) vstart++;
        size_t vlen = (size_t)(eol - vstart);
        char *name = malloc(nlen + 1);
        char *val  = malloc(vlen + 1);
        if (!name || !val) { free(name); free(val); return -1; }
        memcpy(name, p, nlen); name[nlen] = '\0';
        memcpy(val, vstart, vlen); val[vlen] = '\0';
        req->headers[req->n_headers].name = name;
        req->headers[req->n_headers].value = val;
        req->n_headers++;
        p = eol + 2;
    }
    return (ssize_t)hdr_len;
}

const char *htsrv_header(const htsrv_request_t *req, const char *name)
{
    for (int i = 0; i < req->n_headers; i++) {
        if (strcasecmp(req->headers[i].name, name) == 0) return req->headers[i].value;
    }
    return NULL;
}
