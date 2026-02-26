/**
 * @file login_sample.c
 * @brief NIM SDK login sample
 *
 * Demonstrates how to initialize the SDK, login with credentials,
 * wait for the login result, and then logout and cleanup.
 *
 * Uses libuv event loop (via common/event_loop) to drive async SDK callbacks.
 *
 * Credentials can be provided via (highest to lowest precedence):
 *   1. Command-line arguments: --appkey, --account, --token
 *   2. Shell environment variables: NIM_APPKEY, NIM_ACCOUNT, NIM_TOKEN
 *   3. .env.local file (gitignored, for local secrets)
 *   4. .env file (shared defaults)
 *
 * Quick start:
 *   cp .env.example .env.local   # then edit with your credentials
 *   ./login_sample
 */

#include <stdio.h>
#include <string.h>

#include "nim_client.h"
#include "nim_client_def.h"
#include "nim_sample_util.h"

/* ------------------------------------------------------------------ */
/*  Post-login business logic                                          */
/* ------------------------------------------------------------------ */

static void do_after_login(void* data) {
    (void)data;

    int state = nim_client_get_login_state("");
    printf("[status] login state: %s\n", (state == kNIMLoginStateLogin) ? "logged in" : "not logged in");

    nim_sample_set_result(0);
    nim_sample_logout_and_exit(NULL);
}

/* ------------------------------------------------------------------ */
/*  Argument parsing                                                   */
/* ------------------------------------------------------------------ */

static void print_usage(const char* prog) {
    printf(
        "Usage: %s [OPTIONS]\n"
        "\n"
        "Options:\n"
        "  --appkey  <APPKEY>   Application key\n"
        "  --account <ACCOUNT>  User account\n"
        "  --token   <TOKEN>    Login token\n"
        "  --env-dir <DIR>      Directory containing .env / .env.local\n"
        "  --help               Show this message\n"
        "\n"
        "Precedence: CLI args > shell env > .env.local > .env\n"
        "\n"
        "Quick start:\n"
        "  cp .env.example .env.local   # fill in your credentials\n"
        "  ./%s\n",
        prog, prog);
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

    if (!nim_sample_validate_args(&args, argv[0]))
        return 1;

    printf("NIM SDK Login Sample\n");
    printf("  appkey:  %s\n", args.appkey);
    printf("  account: %s\n", args.account);
    printf("  token:   %s***\n", (strlen(args.token) > 4) ? "****" : "");

    if (nim_sample_init(&args, "login_sample", "login_sample_db_key_0000") != 0)
        return 1;

    return nim_sample_login_and_run(&args, do_after_login, 30000);
}
