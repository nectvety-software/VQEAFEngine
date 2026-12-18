/* Host probe for qeaf_json.h: parsing, lookups, decoding, errors, writer. */
#include "qeaf_json.h"

#include <stdio.h>
#include <string.h>

static int failures;

#define CHECK(cond) do { \
        if(!(cond)) { \
            printf("FAIL %d: %s\n", __LINE__, #cond); \
            failures++; \
        } \
    } while(0)

int main(void)
{
    static const char text[] =
        "{\"name\":\"VPN X-95\",\"version\":3,\"tags\":[\"vpn\",\"sstp\"],"
        "\"ok\":true,\"no\":false,\"x\":null,"
        "\"note\":\"a\\nb \\u00e9 \\ud83d\\ude00\",\"nested\":{\"k\":-12}}";
    qeaf_json_value nodes[48];
    qeaf_json_doc doc = { nodes, 48, 0 };
    qeaf_json_error err;

    CHECK(qeaf_json_parse(&doc, text, sizeof(text) - 1, &err) == 0);
    int root = qeaf_json_root(&doc);
    CHECK(qeaf_json_type_of(&doc, root) == QEAF_JSON_OBJECT);

    char buf[64];
    int name = qeaf_json_object_get(&doc, text, root, "name");
    CHECK(name >= 0);
    CHECK(qeaf_json_string(&doc, text, name, buf, sizeof(buf)) == 8);
    CHECK(strcmp(buf, "VPN X-95") == 0);

    int32_t number = 0;
    CHECK(qeaf_json_i32(&doc, text,
                        qeaf_json_object_get(&doc, text, root, "version"),
                        &number) == 0);
    CHECK(number == 3);

    int tags = qeaf_json_object_get(&doc, text, root, "tags");
    CHECK(qeaf_json_array_size(&doc, tags) == 2);
    CHECK(qeaf_json_string(&doc, text, qeaf_json_array_at(&doc, tags, 1), buf,
                           sizeof(buf)) == 4);
    CHECK(strcmp(buf, "sstp") == 0);

    CHECK(qeaf_json_bool(&doc, qeaf_json_object_get(&doc, text, root, "ok")) == 1);
    CHECK(qeaf_json_bool(&doc, qeaf_json_object_get(&doc, text, root, "no")) == 0);
    CHECK(qeaf_json_type_of(&doc, qeaf_json_object_get(&doc, text, root, "x")) ==
          QEAF_JSON_NULL);

    int note = qeaf_json_object_get(&doc, text, root, "note");
    int note_len = qeaf_json_string(&doc, text, note, buf, sizeof(buf));
    CHECK(note_len == 11);
    CHECK(buf[1] == '\n');
    CHECK((unsigned char)buf[4] == 0xC3); /* 'e' + acute as UTF-8 */

    int nested = qeaf_json_object_get(&doc, text, root, "nested");
    CHECK(qeaf_json_i32(&doc, text,
                        qeaf_json_object_get(&doc, text, nested, "k"),
                        &number) == 0);
    CHECK(number == -12);

    CHECK(qeaf_json_number_text(&doc, text,
                                qeaf_json_object_get(&doc, text, root, "version"),
                                buf, sizeof(buf)) == 1);
    CHECK(buf[0] == '3');

    /* Malformed inputs must fail with a located error. */
    static const char bad_trailing[] = "{\"a\":1,}";
    static const char bad_string[] = "\"abc";
    static const char bad_escape[] = "{\"a\":\"\\q\"}";
    static const char bad_array[] = "[1,2";
    static const char bad_junk[] = "{\"a\":1} x";
    const char *bad[] = { bad_trailing, bad_string, bad_escape, bad_array, bad_junk };
    for(unsigned i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
        size_t len = strlen(bad[i]);
        CHECK(qeaf_json_parse(&doc, bad[i], len, &err) != 0);
        CHECK(err.line == 1);
        CHECK(err.column > 0);
        CHECK(err.message[0] != '\0');
    }

    /* A too-small node pool is an error, not an overflow. */
    qeaf_json_doc small = { nodes, 2, 0 };
    static const char arr[] = "[1,2,3]";
    CHECK(qeaf_json_parse(&small, arr, sizeof(arr) - 1, &err) != 0);

    /* Writer: escaping and overflow. */
    char out[32];
    qeaf_json_writer writer;
    qeaf_json_writer_init(&writer, out, sizeof(out));
    qeaf_json_write_key(&writer, "k");
    qeaf_json_write_string(&writer, "a\"b\n");
    CHECK(strcmp(out, "\"k\":\"a\\\"b\\n\"") == 0);
    CHECK(qeaf_json_writer_ok(&writer));
    CHECK(qeaf_json_writer_length(&writer) == 12);

    qeaf_json_writer_init(&writer, out, 4);
    qeaf_json_write_raw(&writer, "abcdef");
    CHECK(!qeaf_json_writer_ok(&writer));

    if(failures == 0) printf("JSON probe OK\n");
    return failures != 0;
}
