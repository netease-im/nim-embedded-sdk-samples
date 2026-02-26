/**
 * @file nim_sample_util.c
 * @brief Sample 公共工具实现
 */

#include "nim_sample_util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <cJSON.h>

#include "env_loader.h"
#include "event_loop.h"
#include "nim_client.h"
#include "nim_client_def.h"
#include "nim_res_code_def.h"

/* ------------------------------------------------------------------ */
/*  String helpers                                                     */
/* ------------------------------------------------------------------ */

const char* nim_sample_login_step_str(int step) {
    switch (step) {
        case kNIMLoginStepLinking:
            return "connecting";
        case kNIMLoginStepLink:
            return "connected";
        case kNIMLoginStepLogining:
            return "authenticating";
        case kNIMLoginStepLogin:
            return "authenticated";
        default:
            return "unknown";
    }
}

const char* nim_sample_res_code_str(int code) {
    switch (code) {
        case kNIMResSuccess:
            return "success";
        case kNIMResUidPassError:
            return "invalid account or token";
        case kNIMResForbidden:
            return "forbidden";
        case kNIMResTimeoutError:
            return "timeout";
        case kNIMResParameterError:
            return "invalid parameter";
        case kNIMResConnectionError:
            return "connection error";
        case kNIMResFrequently:
            return "rate limited";
        case kNIMResAccountBlock:
            return "account blocked";
        case 404:
            return "not found";
        case kNIMLocalResParameterError:
            return "local parameter error";
        case kNIMLocalResExceedLimit:
            return "local exceed limit (timeout or missing param)";
        case kNIMLocalResMsgFileNotExist:
            return "local file not found";
        case kNIMLocalResMsgSendNosError:
            return "NOS upload failed";
        default:
            return "unknown";
    }
}

/* ------------------------------------------------------------------ */
/*  Data directory                                                     */
/* ------------------------------------------------------------------ */

const char* nim_sample_get_data_dir(const char* sample_name) {
    static char path[4096];
#ifdef _WIN32
    const char* base = getenv("LOCALAPPDATA");
    if (!base)
        base = getenv("APPDATA");
    if (!base)
        base = "C:\\Temp";
    snprintf(path, sizeof(path), "%s\\nim_%s", base, sample_name);
#else
    const char* base = getenv("HOME");
    if (!base)
        base = "/tmp";
    snprintf(path, sizeof(path), "%s/.nim_%s", base, sample_name);
#endif
    return path;
}

/* ------------------------------------------------------------------ */
/*  Internal: init config builder                                      */
/* ------------------------------------------------------------------ */

static char* build_init_config(const char* appkey, const char* db_key) {
    cJSON* root = cJSON_CreateObject();
    if (!root)
        return NULL;

    cJSON_AddStringToObject(root, kNIMAppKey, appkey);

    cJSON* global = cJSON_AddObjectToObject(root, kNIMGlobalConfig);
    if (global) {
        cJSON_AddStringToObject(global, kNIMDataBaseEncryptKey, db_key);
        cJSON_AddNumberToObject(global, kNIMSDKLogLevel, kNIMSDKLogLevelPro);
    }

    char* json_str = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    return json_str;
}

/* ------------------------------------------------------------------ */
/*  CLI argument parsing                                               */
/* ------------------------------------------------------------------ */

void nim_sample_parse_args(int argc, char* argv[], nim_sample_args_t* args) {
    memset(args, 0, sizeof(*args));

    const char* cli_appkey = NULL;
    const char* cli_account = NULL;
    const char* cli_token = NULL;
    const char* env_dir = NULL;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
            args->help = true;
        } else if (strcmp(argv[i], "--appkey") == 0 && i + 1 < argc) {
            cli_appkey = argv[++i];
        } else if (strcmp(argv[i], "--account") == 0 && i + 1 < argc) {
            cli_account = argv[++i];
        } else if (strcmp(argv[i], "--token") == 0 && i + 1 < argc) {
            cli_token = argv[++i];
        } else if (strcmp(argv[i], "--env-dir") == 0 && i + 1 < argc) {
            env_dir = argv[++i];
        }
        /* Unknown args are silently skipped — sample handles them */
    }

    nim_env_load(env_dir);
    args->env_dir = env_dir;

    args->appkey = cli_appkey ? cli_appkey : nim_env_get("NIM_APPKEY", NULL);
    args->account = cli_account ? cli_account : nim_env_get("NIM_ACCOUNT", NULL);
    args->token = cli_token ? cli_token : nim_env_get("NIM_TOKEN", NULL);
}

bool nim_sample_validate_args(const nim_sample_args_t* args, const char* prog) {
    if (args->appkey && args->account && args->token)
        return true;

    fprintf(stderr, "Error: missing required parameters.\n");
    if (!args->appkey)
        fprintf(stderr, "  - appkey:  set --appkey, NIM_APPKEY, or in .env.local\n");
    if (!args->account)
        fprintf(stderr, "  - account: set --account, NIM_ACCOUNT, or in .env.local\n");
    if (!args->token)
        fprintf(stderr, "  - token:   set --token, NIM_TOKEN, or in .env.local\n");
    fprintf(stderr, "\nRun '%s --help' for usage.\n", prog);
    return false;
}

/* ------------------------------------------------------------------ */
/*  Internal global state for login/logout lifecycle                   */
/* ------------------------------------------------------------------ */

static int g_login_result = -1;
static int g_sample_result = -1;
static void (*g_on_login_ok)(void* data) = NULL;

/* ------------------------------------------------------------------ */
/*  Internal: logout / cleanup chain                                   */
/* ------------------------------------------------------------------ */

static void do_cleanup_and_exit(void* data) {
    (void)data;
    printf("[cleanup] cleaning up SDK ...\n");
    nim_client_cleanup("");
    printf("[cleanup] done\n");
    nim_loop_stop();
}

static void handle_logout_event(void* data) {
    (void)data;
    printf("[logout] done\n");
    nim_loop_post(do_cleanup_and_exit, NULL);
}

static void on_logout_callback(const char* json_params, const void* user_data) {
    (void)json_params;
    (void)user_data;
    nim_loop_post(handle_logout_event, NULL);
}

static void do_logout(void* data) {
    (void)data;
    printf("\n[logout] logging out ...\n");
    nim_client_logout(kNIMLogoutAppExit, "", on_logout_callback, NULL);
}

/* ------------------------------------------------------------------ */
/*  Internal: login callback chain                                     */
/* ------------------------------------------------------------------ */

typedef struct {
    int err_code;
    int login_step;
    bool relogin;
    bool retrying;
} login_event_t;

static void handle_login_event(void* data) {
    login_event_t* ev = (login_event_t*)data;

    printf("[login] step=%s(%d)  code=%d(%s)  relogin=%s  retrying=%s\n", nim_sample_login_step_str(ev->login_step),
        ev->login_step, ev->err_code, nim_sample_res_code_str(ev->err_code), ev->relogin ? "true" : "false",
        ev->retrying ? "true" : "false");

    if (ev->login_step == kNIMLoginStepLogin) {
        g_login_result = ev->err_code;

        if (ev->err_code == kNIMResSuccess) {
            printf("\n[login] login succeeded!\n");

            if (g_on_login_ok)
                nim_loop_post_delayed(g_on_login_ok, NULL, 500);
            else
                nim_loop_post_delayed(do_logout, NULL, 500);
        } else {
            fprintf(
                stderr, "\n[login] login failed: code=%d (%s)\n", ev->err_code, nim_sample_res_code_str(ev->err_code));
            nim_loop_post_delayed(do_logout, NULL, 500);
        }
    }

    free(ev);
}

static void on_login_callback(const char* json_params, const void* user_data) {
    (void)user_data;

    login_event_t* ev = (login_event_t*)calloc(1, sizeof(login_event_t));
    if (!ev)
        return;

    cJSON* root = cJSON_Parse(json_params);
    if (!root) {
        ev->err_code = -1;
        ev->login_step = kNIMLoginStepLogin;
        nim_loop_post(handle_login_event, ev);
        return;
    }

    cJSON* item = cJSON_GetObjectItemCaseSensitive(root, kNIMErrorCode);
    if (cJSON_IsNumber(item))
        ev->err_code = item->valueint;

    item = cJSON_GetObjectItemCaseSensitive(root, kNIMLoginStep);
    if (cJSON_IsNumber(item))
        ev->login_step = item->valueint;

    item = cJSON_GetObjectItemCaseSensitive(root, kNIMRelogin);
    if (cJSON_IsBool(item))
        ev->relogin = cJSON_IsTrue(item);

    item = cJSON_GetObjectItemCaseSensitive(root, kNIMRetrying);
    if (cJSON_IsBool(item))
        ev->retrying = cJSON_IsTrue(item);

    cJSON_Delete(root);

    nim_loop_post(handle_login_event, ev);
}

/* ------------------------------------------------------------------ */
/*  Internal: timeout                                                  */
/* ------------------------------------------------------------------ */

static void do_timeout(void* data) {
    (void)data;
    if (g_login_result >= 0 && g_login_result != kNIMResSuccess)
        return; /* already handling failure */
    if (g_login_result < 0) {
        fprintf(stderr, "\n[login] timed out\n");
        g_login_result = kNIMResTimeoutError;
    }
    do_logout(NULL);
}

/* ------------------------------------------------------------------ */
/*  Public API                                                         */
/* ------------------------------------------------------------------ */

int nim_sample_init(const nim_sample_args_t* args, const char* sample_name, const char* db_key) {
    printf("\n[init] initializing SDK ...\n");

    char* init_config = build_init_config(args->appkey, db_key);
    if (!init_config) {
        fprintf(stderr, "[init] failed to build config JSON\n");
        return -1;
    }

    bool init_ok = nim_client_init(nim_sample_get_data_dir(sample_name), "", init_config);
    free(init_config);

    if (!init_ok) {
        fprintf(stderr, "[init] nim_client_init failed\n");
        return -1;
    }
    printf("[init] SDK initialized successfully\n");

    if (nim_loop_init() != 0) {
        fprintf(stderr, "[init] event loop init failed\n");
        nim_client_cleanup("");
        return -1;
    }

    return 0;
}

int nim_sample_login_and_run(const nim_sample_args_t* args, void (*on_login_ok)(void* data), int timeout_ms) {
    g_login_result = -1;
    g_sample_result = -1;
    g_on_login_ok = on_login_ok;

    printf("\n[login] logging in ...\n");
    nim_client_login(args->appkey, args->account, args->token, "", on_login_callback, NULL);

    if (timeout_ms > 0)
        nim_loop_post_delayed(do_timeout, NULL, (uint64_t)timeout_ms);

    nim_loop_run();
    nim_loop_destroy();

    return (g_sample_result == 0) ? 0 : 1;
}

void nim_sample_set_result(int result) {
    g_sample_result = result;
}

void nim_sample_logout_and_exit(void* data) {
    (void)data;
    nim_loop_post_delayed(do_logout, NULL, 500);
}
