/* Host probe for qeaf_permissions.h. Prints the catalog and policy decisions;
 * the last line is ALL PASS only when the internal CHECKs held too. */
#include <stdio.h>
#include <string.h>

#include "qeaf_permissions.h"

static int g_failures;

#define CHECK(cond) do {                                                      \
    if(!(cond)) {                                                             \
        printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                \
        g_failures++;                                                         \
    }                                                                         \
} while(0)

static int QEAF_APP_CALL fake_request(const char *permission)
{
    if(permission != NULL && strcmp(permission, "ui.display") == 0) return 0;
    return -1;
}

int main(void)
{
    printf("catalog n=%d\n", (int)QEAF_PERM_CATALOG_COUNT);
    for(int32_t i = 0; i < QEAF_PERM_CATALOG_COUNT; i++) {
        const qeaf_perm_info_t *p = &qeaf_perm_catalog[i];
        printf("perm %s bit=%u group=%u class=%s one=%u ind=%u\n", p->name,
               (unsigned)p->bit, (unsigned)p->group,
               qeaf_perm_class_name(p->klass), (unsigned)p->one_time,
               (unsigned)p->indicator);
    }

    const char *abi[] = { "ui.display", "input.receive", "storage.read",
                          "storage.write.app", "media.read", "net.internet" };
    const char *net[] = { "net.internet" };
    const char *unknown[] = { "nope" };
    uint32_t mask = qeaf_perm_mask(abi, 6);
    CHECK(mask == (QEAF_PERM_UI_DISPLAY | QEAF_PERM_INPUT_RECEIVE |
                   QEAF_PERM_STORAGE_READ | QEAF_PERM_STORAGE_WRITE_APP |
                   QEAF_PERM_MEDIA_READ | QEAF_PERM_NET_INTERNET));
    printf("mask abi=%u net=%u unknown=%u\n", (unsigned)mask,
           (unsigned)qeaf_perm_mask(net, 1),
           (unsigned)qeaf_perm_mask(unknown, 1));

    printf("granted ui=%d storage=%d\n",
           qeaf_perm_granted(QEAF_PERM_UI_DISPLAY, "ui.display"),
           qeaf_perm_granted(QEAF_PERM_UI_DISPLAY, "storage.read"));
    CHECK(qeaf_perm_granted(QEAF_PERM_UI_DISPLAY, "camera") == 0);

    printf("available camera=%d net=%d\n", qeaf_perm_available("camera"),
           qeaf_perm_available("net.internet"));
    printf("class camera=%s special=%s\n",
           qeaf_perm_class_name(qeaf_perm_info("camera")->klass),
           qeaf_perm_class_name(qeaf_perm_info("settings.accessibility")->klass));
    printf("dialog storage=%d camera=%d\n",
           qeaf_perm_needs_dialog("storage.read"),
           qeaf_perm_needs_dialog("camera"));
    printf("settings background.location=%d accessibility=%d\n",
           qeaf_perm_needs_settings("background.location"),
           qeaf_perm_needs_settings("settings.accessibility"));
    printf("one_time camera=%d storage=%d\n", qeaf_perm_is_one_time("camera"),
           qeaf_perm_is_one_time("storage.read"));
    printf("indicator record_audio=%d storage=%d\n",
           qeaf_perm_shows_indicator("record_audio"),
           qeaf_perm_shows_indicator("storage.read"));
    printf("auto_reset 89=%d 90=%d\n", qeaf_perm_should_auto_reset(89),
           qeaf_perm_should_auto_reset(90));

    qeaf_app_api_v6 api;
    memset(&api, 0, sizeof(api));
    api.request_permission = fake_request;
    printf("c-only request ok=%d denied=%d null=%d\n",
           qeaf_perm_request(&api, "ui.display"),
           qeaf_perm_request(&api, "camera"),
           qeaf_perm_request(NULL, "ui.display"));
    CHECK(qeaf_perm_request(&api, "ui.display") == 0);
    CHECK(qeaf_perm_request(&api, "camera") == -1);

    if(g_failures == 0) {
        printf("ALL PASS\n");
    } else {
        printf("FAILURES %d\n", g_failures);
    }
    return g_failures != 0;
}
