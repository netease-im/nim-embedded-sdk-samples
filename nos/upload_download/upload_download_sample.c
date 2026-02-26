/**
 * @file upload_download_sample.c
 * @brief NIM SDK NOS 云存储上传/下载示例
 *
 * 场景描述：
 *   演示如何使用 NIM SDK 的 NOS 云存储服务进行文件上传和下载。
 *   登录成功后，先将本地文件上传至 NOS 云端获取 URL，再通过该 URL
 *   下载文件到本地指定路径，展示完整的文件上传/下载流程。
 *
 * 涉及接口：
 *   - nim_client_init            初始化 SDK
 *   - nim_client_login           登录
 *   - nim_nos_init_config        初始化 NOS 场景标签配置
 *   - nim_nos_reg_upload_cb      注册全局上传回调
 *   - nim_nos_reg_download_cb    注册全局下载回调
 *   - nim_nos_upload2            上传文件（带场景标签）
 *   - nim_nos_download           通过 URL 下载文件
 *   - nim_client_logout          登出
 *   - nim_client_cleanup         清理 SDK
 *
 * 凭证来源（优先级由高到低）：
 *   1. 命令行参数: --appkey, --account, --token, --file, --download-path
 *   2. Shell 环境变量: NIM_APPKEY, NIM_ACCOUNT, NIM_TOKEN
 *   3. .env.local 文件（本地密钥，不提交版本控制）
 *   4. .env 文件（共享默认值）
 *
 * 快速开始：
 *   cp .env.example .env.local   # 填写凭证
 *   ./upload_download_sample --file /path/to/local/file.txt
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <cJSON.h>

#include "env_loader.h"
#include "event_loop.h"
#include "nim_nos.h"
#include "nim_nos_def.h"
#include "nim_res_code_def.h"
#include "nim_sample_util.h"

/* ------------------------------------------------------------------ */
/*  Global state                                                       */
/* ------------------------------------------------------------------ */

static const char* g_upload_file = NULL;
static const char* g_download_path = NULL;
static char g_uploaded_url[4096] = {0};

/* ------------------------------------------------------------------ */
/*  Forward declarations                                               */
/* ------------------------------------------------------------------ */

static void do_download_file(void* data);

/* ------------------------------------------------------------------ */
/*  NOS init config callback                                           */
/* ------------------------------------------------------------------ */

typedef struct {
    int result_type;
} nos_init_config_event_t;

static void handle_nos_init_config(void* data) {
    nos_init_config_event_t* ev = (nos_init_config_event_t*)data;
    if (ev->result_type == kNIMNosInitConfResTypeSuccess || ev->result_type == kNIMNosInitConfResTypePartSuccessful) {
        printf("[nos] init config success (type=%d)\n", ev->result_type);
    } else {
        printf("[nos] init config result: type=%d\n", ev->result_type);
    }
    free(ev);
}

static void on_nos_init_config_callback(enum NIMNosInitConfigResultType rescode,
    const char* json_result,
    const char* json_extension,
    const void* user_data) {
    (void)json_result;
    (void)json_extension;
    (void)user_data;

    nos_init_config_event_t* ev = (nos_init_config_event_t*)calloc(1, sizeof(nos_init_config_event_t));
    if (!ev)
        return;
    ev->result_type = (int)rescode;
    nim_loop_post(handle_nos_init_config, ev);
}

/* ------------------------------------------------------------------ */
/*  Upload callbacks                                                   */
/* ------------------------------------------------------------------ */

typedef struct {
    int rescode;
    char url[4096];
} upload_result_event_t;

/**
 * 主线程处理上传结果
 */
static void handle_upload_result(void* data) {
    upload_result_event_t* ev = (upload_result_event_t*)data;

    printf("\n[upload] result: code=%d (%s)\n", ev->rescode, nim_sample_res_code_str(ev->rescode));

    if (ev->rescode == kNIMResSuccess) {
        printf("[upload] url: %s\n", ev->url);
        snprintf(g_uploaded_url, sizeof(g_uploaded_url), "%s", ev->url);

        if (g_download_path) {
            printf("\n[download] starting download to: %s\n", g_download_path);
            nim_loop_post(do_download_file, NULL);
        } else {
            printf("\n[info] no --download-path specified, skipping download step\n");
            nim_sample_set_result(0);
            nim_loop_post_delayed(nim_sample_logout_and_exit, NULL, 1000);
        }
    } else {
        fprintf(stderr, "[upload] failed: code=%d\n", ev->rescode);
        nim_sample_logout_and_exit(NULL);
    }

    free(ev);
}

/**
 * SDK 上传完成回调（后台线程）
 *
 * nim_nos_upload_cb_func:
 *   void (*)(int rescode, const char* url, const char* json_extension, const void* user_data)
 */
static void on_upload_callback(int rescode, const char* url, const char* json_extension, const void* user_data) {
    (void)json_extension;
    (void)user_data;

    upload_result_event_t* ev = (upload_result_event_t*)calloc(1, sizeof(upload_result_event_t));
    if (!ev)
        return;

    ev->rescode = rescode;
    if (url)
        snprintf(ev->url, sizeof(ev->url), "%s", url);

    nim_loop_post(handle_upload_result, ev);
}

/**
 * SDK 上传进度回调（后台线程）
 *
 * nim_nos_upload_prg_cb_func:
 *   void (*)(int64_t uploaded_size, int64_t file_size, const char* json_extension, const void* user_data)
 */
static void on_upload_progress_callback(int64_t uploaded_size,
    int64_t file_size,
    const char* json_extension,
    const void* user_data) {
    (void)json_extension;
    (void)user_data;

    if (file_size > 0) {
        int percent = (int)(uploaded_size * 100 / file_size);
        printf(
            "\r[upload] progress: %lld / %lld bytes (%d%%)", (long long)uploaded_size, (long long)file_size, percent);
        fflush(stdout);
        if (uploaded_size >= file_size)
            printf("\n");
    }
}

/* ------------------------------------------------------------------ */
/*  Download callbacks                                                 */
/* ------------------------------------------------------------------ */

typedef struct {
    int rescode;
    char file_path[4096];
    char call_id[256];
    char res_id[256];
} download_result_event_t;

/**
 * 主线程处理下载结果
 */
static void handle_download_result(void* data) {
    download_result_event_t* ev = (download_result_event_t*)data;

    printf("\n[download] result: code=%d (%s)\n", ev->rescode, nim_sample_res_code_str(ev->rescode));

    if (ev->rescode == kNIMResSuccess) {
        printf("[download] saved to: %s\n", ev->file_path);
        nim_sample_set_result(0);
    } else {
        fprintf(stderr, "[download] failed: code=%d\n", ev->rescode);
    }

    nim_loop_post_delayed(nim_sample_logout_and_exit, NULL, 1000);
    free(ev);
}

/**
 * SDK 下载完成回调（后台线程）
 *
 * nim_nos_download_cb_func:
 *   void (*)(int rescode, const char* file_path, const char* call_id,
 *            const char* res_id, const char* json_extension, const void* user_data)
 */
static void on_download_callback(int rescode,
    const char* file_path,
    const char* call_id,
    const char* res_id,
    const char* json_extension,
    const void* user_data) {
    (void)json_extension;
    (void)user_data;

    download_result_event_t* ev = (download_result_event_t*)calloc(1, sizeof(download_result_event_t));
    if (!ev)
        return;

    ev->rescode = rescode;
    if (file_path)
        snprintf(ev->file_path, sizeof(ev->file_path), "%s", file_path);
    if (call_id)
        snprintf(ev->call_id, sizeof(ev->call_id), "%s", call_id);
    if (res_id)
        snprintf(ev->res_id, sizeof(ev->res_id), "%s", res_id);

    nim_loop_post(handle_download_result, ev);
}

/**
 * SDK 下载进度回调（后台线程）
 *
 * nim_nos_download_prg_cb_func:
 *   void (*)(int64_t downloaded_size, int64_t file_size, const char* json_extension, const void* user_data)
 */
static void on_download_progress_callback(int64_t downloaded_size,
    int64_t file_size,
    const char* json_extension,
    const void* user_data) {
    (void)json_extension;
    (void)user_data;

    if (file_size > 0) {
        int percent = (int)(downloaded_size * 100 / file_size);
        printf("\r[download] progress: %lld / %lld bytes (%d%%)", (long long)downloaded_size, (long long)file_size,
            percent);
        fflush(stdout);
        if (downloaded_size >= file_size)
            printf("\n");
    }
}

/* ------------------------------------------------------------------ */
/*  Global callbacks (for automatic SDK-triggered transfers)           */
/* ------------------------------------------------------------------ */

/**
 * 全局上传回调 — 由 SDK 内部触发的上传任务通知
 */
static void on_global_upload_callback(int rescode, const char* url, const char* json_extension, const void* user_data) {
    (void)json_extension;
    (void)user_data;
    printf("[nos-global-upload] rescode=%d, url=%s\n", rescode, url ? url : "(null)");
}

/**
 * 全局下载回调 — 由 SDK 内部触发的下载任务通知（如收到图片/语音消息自动下载）
 */
static void on_global_download_callback(int rescode,
    const char* file_path,
    const char* call_id,
    const char* res_id,
    const char* json_extension,
    const void* user_data) {
    (void)json_extension;
    (void)user_data;
    printf("[nos-global-download] rescode=%d, file=%s, call_id=%s, res_id=%s\n", rescode,
        file_path ? file_path : "(null)", call_id ? call_id : "(null)", res_id ? res_id : "(null)");
}

/* ------------------------------------------------------------------ */
/*  Main-thread actions                                                */
/* ------------------------------------------------------------------ */

/**
 * 在主线程发起下载
 */
static void do_download_file(void* data) {
    (void)data;

    if (g_uploaded_url[0] == '\0') {
        fprintf(stderr, "[download] no URL available for download\n");
        nim_sample_logout_and_exit(NULL);
        return;
    }

    printf("[download] downloading from: %s\n", g_uploaded_url);
    nim_nos_download(g_uploaded_url, on_download_callback, NULL, on_download_progress_callback, NULL);
}

/**
 * 在主线程发起上传
 */
static void do_upload_file(void* data) {
    (void)data;

    printf("[upload] uploading file: %s\n", g_upload_file);
    printf("[upload] using tag: %s\n", kNIMNosDefaultTagResource);

    nim_nos_upload2(
        g_upload_file, kNIMNosDefaultTagResource, on_upload_callback, NULL, on_upload_progress_callback, NULL);
}

/**
 * 登录成功后的业务入口 —— 注册回调并开始上传
 */
static void do_register_and_upload(void* data) {
    (void)data;

    /* 注册全局上传/下载回调 */
    printf("[init] registering NOS global callbacks ...\n");
    nim_nos_reg_upload_cb(on_global_upload_callback, NULL);
    nim_nos_reg_download_cb(on_global_download_callback, NULL);
    printf("[init] NOS global callbacks registered\n");

    /* 初始化 NOS 场景标签配置（可选，使用缺省标签时可跳过） */
    printf("[init] initializing NOS config ...\n");
    cJSON* tags = cJSON_CreateArray();
    cJSON* tag_item = cJSON_CreateObject();
    cJSON_AddStringToObject(tag_item, kNIMNosUploadTagName, kNIMNosDefaultTagResource);
    cJSON_AddNumberToObject(tag_item, kNIMNosUploadTagSurvivalTime, 604800); /* 7 days */
    cJSON_AddItemToArray(tags, tag_item);
    char* tags_json = cJSON_PrintUnformatted(tags);
    cJSON_Delete(tags);

    nim_nos_init_config(tags_json, on_nos_init_config_callback, "", NULL);
    free(tags_json);

    /* 开始上传文件 */
    nim_loop_post_delayed(do_upload_file, NULL, 500);
}

/* ------------------------------------------------------------------ */
/*  Argument parsing                                                   */
/* ------------------------------------------------------------------ */

static void print_usage(const char* prog) {
    printf(
        "Usage: %s [OPTIONS]\n"
        "\n"
        "Options:\n"
        "  --appkey        <APPKEY>    Application key\n"
        "  --account       <ACCOUNT>   User account\n"
        "  --token         <TOKEN>     Login token\n"
        "  --file          <PATH>      Local file path to upload (required, UTF-8)\n"
        "  --download-path <PATH>      Local path to save downloaded file (optional)\n"
        "  --env-dir       <DIR>       Directory containing .env / .env.local\n"
        "  --help                      Show this message\n"
        "\n"
        "Precedence: CLI args > shell env > .env.local > .env\n"
        "\n"
        "Quick start:\n"
        "  cp .env.example .env.local   # fill in your credentials\n"
        "  ./%s --file /path/to/file.txt\n"
        "\n"
        "Examples:\n"
        "  # Upload only:\n"
        "  ./%s --file ./test.txt\n"
        "\n"
        "  # Upload then download:\n"
        "  ./%s --file ./test.txt --download-path ./downloaded_test.txt\n",
        prog, prog, prog, prog);
}

/* ------------------------------------------------------------------ */
/*  main                                                               */
/* ------------------------------------------------------------------ */

int main(int argc, char* argv[]) {
    nim_sample_args_t args;
    nim_sample_parse_args(argc, argv, &args);

    if (args.help) {
        print_usage(argv[0]);
        return 0;
    }

    /* Parse sample-specific args */
    const char* cli_file = NULL;
    const char* cli_download_path = NULL;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--file") == 0 && i + 1 < argc) {
            cli_file = argv[++i];
        } else if (strcmp(argv[i], "--download-path") == 0 && i + 1 < argc) {
            cli_download_path = argv[++i];
        }
    }

    g_upload_file = cli_file;
    g_download_path = cli_download_path;

    if (!nim_sample_validate_args(&args, argv[0]))
        return 1;
    if (!g_upload_file) {
        fprintf(stderr, "Error: missing --file <path> (local file to upload)\n");
        return 1;
    }

    printf("NIM SDK NOS Upload/Download Sample\n");
    printf("  appkey:        %s\n", args.appkey);
    printf("  account:       %s\n", args.account);
    printf("  token:         %s***\n", (strlen(args.token) > 4) ? "****" : "");
    printf("  file:          %s\n", g_upload_file);
    printf("  download-path: %s\n", g_download_path ? g_download_path : "(none — upload only)");

    if (nim_sample_init(&args, "nos_upload_download_sample", "nos_sample_db_key_000000000") != 0)
        return 1;

    return nim_sample_login_and_run(&args, do_register_and_upload, 60000);
}
