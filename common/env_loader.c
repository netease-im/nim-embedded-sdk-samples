/**
 * @file env_loader.c
 * @brief Implementation of .env / .env.local file loader
 */

#include "env_loader.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <direct.h>
#define PATH_SEP '\\'
#else
#include <unistd.h>
#define PATH_SEP '/'
#endif

#define MAX_LINE_LEN 4096
#define MAX_PATH_LEN 4096

/* ------------------------------------------------------------------ */
/*  Internal helpers                                                  */
/* ------------------------------------------------------------------ */

/** Trim leading whitespace in-place, return pointer to first non-space. */
static char* trim_left(char* s) {
    while (*s && isspace((unsigned char)*s))
        s++;
    return s;
}

/** Trim trailing whitespace in-place. */
static void trim_right(char* s) {
    size_t len = strlen(s);
    while (len > 0 && isspace((unsigned char)s[len - 1]))
        s[--len] = '\0';
}

/** Strip matching outer quotes (' or ") if present. Modifies in-place. */
static void strip_quotes(char* s) {
    size_t len = strlen(s);
    if (len < 2)
        return;
    if ((s[0] == '"' && s[len - 1] == '"') || (s[0] == '\'' && s[len - 1] == '\'')) {
        memmove(s, s + 1, len - 2);
        s[len - 2] = '\0';
    }
}

/**
 * Set an environment variable (cross-platform).
 * @param overwrite  If 0, do not replace existing values.
 * @return 0 on success.
 */
static int env_set(const char* name, const char* value, int overwrite) {
#ifdef _WIN32
    if (!overwrite) {
        /* Check if already set */
        char* existing = getenv(name);
        if (existing != NULL)
            return 0;
    }
    /* _putenv_s is the safe Windows equivalent */
    return _putenv_s(name, value);
#else
    return setenv(name, value, overwrite);
#endif
}

/* ------------------------------------------------------------------ */
/*  Public API                                                        */
/* ------------------------------------------------------------------ */

int nim_env_load_file(const char* file_path, int overwrite) {
    FILE* fp = fopen(file_path, "r");
    if (!fp)
        return -1;

    char line[MAX_LINE_LEN];
    int count = 0;

    while (fgets(line, sizeof(line), fp)) {
        /* Remove trailing newline */
        trim_right(line);

        /* Skip to first non-whitespace */
        char* p = trim_left(line);

        /* Skip empty lines and comments */
        if (*p == '\0' || *p == '#')
            continue;

        /* Find the '=' separator */
        char* eq = strchr(p, '=');
        if (!eq)
            continue;

        /* Split into key and value */
        *eq = '\0';
        char* key = p;
        char* value = eq + 1;

        /* Trim key (right side, left already trimmed) */
        trim_right(key);
        if (*key == '\0')
            continue;

        /* Trim value */
        value = trim_left(value);
        trim_right(value);

        /* Strip surrounding quotes from value */
        strip_quotes(value);

        /* Set in environment */
        if (env_set(key, value, overwrite) == 0)
            count++;
    }

    fclose(fp);
    return count;
}

int nim_env_load(const char* dir_path) {
    char path_buf[MAX_PATH_LEN];
    char cwd[MAX_PATH_LEN];

    if (!dir_path || dir_path[0] == '\0') {
#ifdef _WIN32
        if (!_getcwd(cwd, sizeof(cwd)))
            return -1;
#else
        if (!getcwd(cwd, sizeof(cwd)))
            return -1;
#endif
        dir_path = cwd;
    }

    int loaded = 0;

    /*
     * Load order: .env.local first, then .env.
     * Neither overwrites existing environment variables (overwrite=0).
     * This gives us the correct precedence:
     *   real env (export/shell) > .env.local > .env
     *
     * Since .env.local is loaded first, its values land in the environment.
     * When .env is loaded next (also overwrite=0), it cannot replace them.
     */

    /* 1. .env.local (local overrides with secrets) */
    snprintf(path_buf, sizeof(path_buf), "%s%c.env.local", dir_path, PATH_SEP);
    if (nim_env_load_file(path_buf, 0) >= 0)
        loaded++;

    /* 2. .env (shared defaults) */
    snprintf(path_buf, sizeof(path_buf), "%s%c.env", dir_path, PATH_SEP);
    if (nim_env_load_file(path_buf, 0) >= 0)
        loaded++;

    return (loaded > 0) ? 0 : -1;
}

const char* nim_env_get(const char* name, const char* default_value) {
    const char* value = getenv(name);
    if (value && value[0] != '\0')
        return value;
    return default_value;
}
