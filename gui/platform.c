#include "platform.h"

#include <SDL_filesystem.h>
#include <SDL_log.h>
#include <stdio.h>

#include "ui/ui_util.h"

static char pref_path[4096] = {0};

void vpi_config_filename(char *out, size_t out_size)
{
    vpi_get_data_filename(out, out_size, "config.xml", NULL);
}

void vpi_get_data_filename(char *out, size_t out_size, const char *filename, const char *preferred_dir)
{
    if (preferred_dir && preferred_dir[0]) {
        snprintf(out, out_size, "%s/%s", preferred_dir, filename);
    } else {
        if (!pref_path[0]) {
            char *s = SDL_GetPrefPath("", "Vanilla");
            vui_strncpy(pref_path, s, sizeof(pref_path));
            SDL_free(s);
        }
        snprintf(out, out_size, "%s%s", pref_path, filename);
    }
}

void vpilog_va(const char *fmt, va_list va)
{
    SDL_LogMessageV(SDL_LOG_CATEGORY_APPLICATION, SDL_LOG_PRIORITY_INFO, fmt, va);
}

void vpilog(const char *fmt, ...)
{
    va_list va;
    va_start(va, fmt);
    vpilog_va(fmt, va);
    va_end(va);
}

void vpi_asset_filename(char *buf, size_t size, const char *type, const char *filename)
{
#if defined(ANDROID)
    snprintf(buf, size, "%s/%s", type, filename);
#elif defined(_WIN32) || defined(__APPLE__)
    char *base_path = SDL_GetBasePath();
    snprintf(buf, size, "%s/assets/%s/%s", base_path, type, filename);
    SDL_free(base_path);
#else
    char *base_path = SDL_GetBasePath();
    snprintf(buf, size, "%s/../share/vanilla/assets/%s/%s", base_path, type, filename);
    SDL_free(base_path);
#endif
}

#ifdef __linux__
#include <linux/nl80211.h>
#include <netlink/netlink.h>
#include <netlink/msg.h>
#include <netlink/attr.h>
#include <netlink/genl/ctrl.h>
#include <netlink/genl/genl.h>

static int read_country(struct nl_msg *msg, void *result)
{
    struct nlattr *a[NL80211_ATTR_MAX + 1];

    if (genlmsg_parse(nlmsg_hdr(msg), 0, a, NL80211_ATTR_MAX, NULL) == 0
        && a[NL80211_ATTR_REG_ALPHA2]
        && nla_len(a[NL80211_ATTR_REG_ALPHA2]) >= 2) {
        *(int *)result = memcmp(nla_data(a[NL80211_ATTR_REG_ALPHA2]), "US", 2) != 0;
    }
    return NL_OK;
}
#endif

int is_wifi_reg_dom_non_us(const char *interface)
{
    int result = 0;
#if defined(__linux__) && !defined(__ANDROID__)
    char path[256];
    unsigned int phy;

    snprintf(path, sizeof(path), "/sys/class/net/%s/phy80211/index", interface);
    FILE *f = fopen(path, "r");
    if (!f) {
        return 0;
    }

    int found = fscanf(f, "%u", &phy) == 1;
    fclose(f);

    if (!found) {
        return 0;
    }

    struct nl_sock *sk = nl_socket_alloc();
    struct nl_msg *msg = NULL;
    int family;
    if (!sk) {
        return 0;
    }

    if (genl_connect(sk) < 0 || (family = genl_ctrl_resolve(sk, "nl80211")) < 0) {
        goto done;
    }

    msg = nlmsg_alloc();
    if (!msg
        || !genlmsg_put(msg, NL_AUTO_PORT, NL_AUTO_SEQ, family, 0, 0, NL80211_CMD_GET_REG, 0)
        || nla_put_u32(msg, NL80211_ATTR_WIPHY, phy) < 0
        || nl_socket_modify_cb(sk, NL_CB_VALID, NL_CB_CUSTOM, read_country, &result) < 0) {
        goto done;
    }

    if (nl_send_sync(sk, msg) < 0) {
        result = 0;
    }

    msg = NULL; // Freed by nl_send_sync

done:
    if (msg) {
        nlmsg_free(msg);
    }

    nl_socket_free(sk);
#endif

    return result;
}
