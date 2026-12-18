/* Host demo of qeaf_json.h: parse a small document and write one back. */
#include "qeaf_json.h"

#include <stdio.h>
#include <string.h>

int main(void)
{
    static const char text[] =
        "{\"name\":\"VPN X-95\",\"version\":3,\"tags\":[\"vpn\",\"sstp\"],"
        "\"ok\":true,\"note\":\"line\\nbreak \\u00e9\"}";
    qeaf_json_value nodes[32];
    qeaf_json_doc doc = { nodes, 32, 0 };
    qeaf_json_error err;
    if(qeaf_json_parse(&doc, text, sizeof(text) - 1, &err) != 0) {
        printf("parse error at %u:%u: %s\n", (unsigned)err.line,
               (unsigned)err.column, err.message);
        return 1;
    }
    int root = qeaf_json_root(&doc);
    char name[32];
    if(qeaf_json_string(&doc, text,
                        qeaf_json_object_get(&doc, text, root, "name"),
                        name, sizeof(name)) < 0)
        return 1;
    printf("name = %s\n", name);

    int32_t version = 0;
    qeaf_json_i32(&doc, text, qeaf_json_object_get(&doc, text, root, "version"),
                  &version);
    printf("version = %d\n", (int)version);

    int tags = qeaf_json_object_get(&doc, text, root, "tags");
    for(int i = 0; i < qeaf_json_array_size(&doc, tags); i++) {
        char tag[16];
        qeaf_json_string(&doc, text, qeaf_json_array_at(&doc, tags, i), tag,
                         sizeof(tag));
        printf("tag[%d] = %s\n", i, tag);
    }

    char out[128];
    qeaf_json_writer writer;
    qeaf_json_writer_init(&writer, out, sizeof(out));
    qeaf_json_write_key(&writer, "hello");
    qeaf_json_write_string(&writer, "world \"x\"");
    if(qeaf_json_writer_ok(&writer))
        printf("writer = %s (%u bytes)\n", out,
               (unsigned)qeaf_json_writer_length(&writer));
    return 0;
}
