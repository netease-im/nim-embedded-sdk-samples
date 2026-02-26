/**
 * @file env_loader.h
 * @brief Load environment variables from .env and .env.local files
 *
 * Follows the same convention as npm/dotenv:
 *   - .env        : shared defaults, committed to version control
 *   - .env.local  : local overrides with secrets, NOT committed (gitignored)
 *
 * Load order (later wins):
 *   1. .env
 *   2. .env.local
 *   3. Real process environment (already set via export / shell)
 *   4. Command-line arguments (handled by the caller)
 *
 * File format:
 *   KEY=VALUE
 *   KEY="VALUE"
 *   KEY='VALUE'
 *   # comment lines are ignored
 *   empty lines are ignored
 *
 * Quoted values have their outer quotes stripped. No variable expansion.
 */

#ifndef NIM_SAMPLES_COMMON_ENV_LOADER_H_
#define NIM_SAMPLES_COMMON_ENV_LOADER_H_

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Load .env and .env.local files from the given directory.
 *
 * Variables are injected into the process environment via setenv/putenv,
 * but existing environment variables are NOT overwritten (real env wins).
 *
 * @param dir_path  Directory containing .env / .env.local (e.g. project root).
 *                  If NULL, uses the current working directory.
 * @return 0 on success, -1 if neither file could be opened (not an error if
 *         only one exists).
 */
int nim_env_load(const char* dir_path);

/**
 * Load a single env file.
 *
 * @param file_path  Full path to the file.
 * @param overwrite  If non-zero, values in this file overwrite previously
 *                   loaded values (but never overwrite real env).
 * @return Number of variables loaded, or -1 on file open error.
 */
int nim_env_load_file(const char* file_path, int overwrite);

/**
 * Get an environment variable with fallback.
 *
 * Checks getenv() — which now includes values loaded from .env files.
 *
 * @param name          Variable name.
 * @param default_value Fallback if not found (may be NULL).
 * @return The value, or default_value if not set.
 */
const char* nim_env_get(const char* name, const char* default_value);

#ifdef __cplusplus
}
#endif

#endif /* NIM_SAMPLES_COMMON_ENV_LOADER_H_ */
