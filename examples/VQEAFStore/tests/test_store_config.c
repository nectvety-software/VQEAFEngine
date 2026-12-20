/* Host unit test for src/store_config.h (compiled by tests/test_store_config.py). */
#include <stdio.h>
#include <string.h>
#include "store_config.h"

static int failures = 0;

#define CHECK(cond) do { \
    if (!(cond)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        failures++; \
    } \
} while (0)

static void test_defaults(void)
{
    store_cfg_t cfg;
    sc_defaults(&cfg);
    CHECK(strcmp(cfg.host, STORE_NET_HOST) == 0);
    CHECK(cfg.port == STORE_NET_PORT);
}

static void test_parse_addr(void)
{
    store_cfg_t cfg;
    sc_defaults(&cfg);
    CHECK(sc_parse_addr("127.0.0.1:8099", &cfg) == STORE_CFG_OK);
    CHECK(strcmp(cfg.host, "127.0.0.1") == 0 && cfg.port == 8099);

    CHECK(sc_parse_addr("192.168.1.20:1", &cfg) == STORE_CFG_OK);
    CHECK(strcmp(cfg.host, "192.168.1.20") == 0 && cfg.port == 1);

    CHECK(sc_parse_addr("  localhost:65535  ", &cfg) == STORE_CFG_OK);
    CHECK(strcmp(cfg.host, "localhost") == 0 && cfg.port == 65535);

    CHECK(sc_parse_addr("my-pc.lan:08099", &cfg) == STORE_CFG_OK);
    CHECK(strcmp(cfg.host, "my-pc.lan") == 0 && cfg.port == 8099);

    /* invalid addresses must be rejected with a specific error */
    CHECK(sc_parse_addr("", &cfg) == STORE_CFG_ERR_EMPTY_HOST);
    CHECK(sc_parse_addr("127.0.0.1", &cfg) == STORE_CFG_ERR_ADDR);
    CHECK(sc_parse_addr(":8099", &cfg) == STORE_CFG_ERR_EMPTY_HOST);
    CHECK(sc_parse_addr("127.0.0.1:", &cfg) == STORE_CFG_ERR_EMPTY_PORT);
    CHECK(sc_parse_addr("127.0.0.1:0", &cfg) == STORE_CFG_ERR_PORT);
    CHECK(sc_parse_addr("127.0.0.1:65536", &cfg) == STORE_CFG_ERR_PORT);
    CHECK(sc_parse_addr("127.0.0.1:999999", &cfg) == STORE_CFG_ERR_PORT);
    CHECK(sc_parse_addr("127.0.0.1:abc", &cfg) == STORE_CFG_ERR_PORT);
    CHECK(sc_parse_addr("127.0.0.1:-1", &cfg) == STORE_CFG_ERR_PORT);
    CHECK(sc_parse_addr("127.0.0.1:80x", &cfg) == STORE_CFG_ERR_PORT);
    CHECK(sc_parse_addr("bad host:8099", &cfg) == STORE_CFG_ERR_HOST);
    CHECK(sc_parse_addr("http://pc:8099", &cfg) == STORE_CFG_ERR_ADDR);
    CHECK(sc_parse_addr("::1:8099", &cfg) == STORE_CFG_ERR_ADDR);
    CHECK(sc_parse_addr("host/name:8099", &cfg) == STORE_CFG_ERR_HOST);
    CHECK(sc_parse_addr("-bad:8099", &cfg) == STORE_CFG_ERR_HOST);
}

static void test_parse_conf(void)
{
    store_cfg_t cfg;
    const char *text =
        "# comment\n"
        "host = 192.168.1.20\n"
        "port = 8099\n"
        "unknown = ignored\n";
    sc_defaults(&cfg);
    CHECK(sc_parse_conf(text, -1, &cfg) == STORE_CFG_OK);
    CHECK(strcmp(cfg.host, "192.168.1.20") == 0 && cfg.port == 8099);

    sc_defaults(&cfg);
    CHECK(sc_parse_conf("addr=10.0.0.5:9000\n", -1, &cfg) == STORE_CFG_OK);
    CHECK(strcmp(cfg.host, "10.0.0.5") == 0 && cfg.port == 9000);

    sc_defaults(&cfg);
    CHECK(sc_parse_conf("10.0.0.6:9001\n", -1, &cfg) == STORE_CFG_OK);
    CHECK(strcmp(cfg.host, "10.0.0.6") == 0 && cfg.port == 9001);

    /* only port overridden: host keeps the default */
    sc_defaults(&cfg);
    CHECK(sc_parse_conf("port=8100\n", -1, &cfg) == STORE_CFG_OK);
    CHECK(strcmp(cfg.host, STORE_NET_HOST) == 0 && cfg.port == 8100);

    sc_defaults(&cfg);
    CHECK(sc_parse_conf("host=\n", -1, &cfg) == STORE_CFG_ERR_EMPTY_HOST);
    CHECK(sc_parse_conf("host=bad host\n", -1, &cfg) == STORE_CFG_ERR_HOST);
    CHECK(sc_parse_conf("port=\n", -1, &cfg) == STORE_CFG_ERR_EMPTY_PORT);
    CHECK(sc_parse_conf("port=0\n", -1, &cfg) == STORE_CFG_ERR_PORT);
    CHECK(sc_parse_conf("port=65536\n", -1, &cfg) == STORE_CFG_ERR_PORT);
    CHECK(sc_parse_conf("port=abc\n", -1, &cfg) == STORE_CFG_ERR_PORT);
    CHECK(sc_parse_conf("addr=\n", -1, &cfg) == STORE_CFG_ERR_ADDR);
}

static void test_parse_json(void)
{
    store_cfg_t cfg;
    sc_defaults(&cfg);
    CHECK(sc_parse_json("{\"host\":\"192.168.0.9\",\"port\":8098}", -1, &cfg) == STORE_CFG_OK);
    CHECK(strcmp(cfg.host, "192.168.0.9") == 0 && cfg.port == 8098);

    sc_defaults(&cfg);
    CHECK(sc_parse_json("{\"addr\": \"10.1.2.3:7000\"}", -1, &cfg) == STORE_CFG_OK);
    CHECK(strcmp(cfg.host, "10.1.2.3") == 0 && cfg.port == 7000);

    sc_defaults(&cfg);
    CHECK(sc_parse_json("{\"port\": \"8097\"}", -1, &cfg) == STORE_CFG_OK);
    CHECK(cfg.port == 8097);

    sc_defaults(&cfg);
    CHECK(sc_parse_json("{\"host\":\"\",\"port\":8099}", -1, &cfg) == STORE_CFG_ERR_EMPTY_HOST);
    CHECK(sc_parse_json("{\"host\":\"pc\",\"port\":70000}", -1, &cfg) == STORE_CFG_ERR_PORT);
    CHECK(sc_parse_json("{\"host\":\"pc\",\"port\":\"x\"}", -1, &cfg) == STORE_CFG_ERR_PORT);
    CHECK(sc_parse_json("{\"addr\":\"bad\"}", -1, &cfg) == STORE_CFG_ERR_ADDR);
}

int main(void)
{
    test_defaults();
    test_parse_addr();
    test_parse_conf();
    test_parse_json();
    if (failures != 0) {
        fprintf(stderr, "STORE_CONFIG_TEST_FAIL failures=%d\n", failures);
        return 1;
    }
    printf("STORE_CONFIG_TEST_PASS\n");
    return 0;
}
