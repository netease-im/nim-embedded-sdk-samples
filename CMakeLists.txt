cmake_minimum_required(VERSION 3.19)

project(nim-samples LANGUAGES C)

# ============================================
# Demonstrate find_package(NIM) usage
# ============================================

# Usage:
#   1. Build and install the SDK first:
#      cmake --preset darwin-release
#      cmake --build --preset darwin-release
#      cmake --install build/darwin-release --prefix /tmp/nim-sdk-install
#
#   2. Build samples against installed SDK:
#      cmake -B build -S samples -DCMAKE_PREFIX_PATH=/tmp/nim-sdk-install
#      cmake --build build

# ============================================
# Third-party dependencies
# ============================================
include(FetchContent)

FetchContent_Declare(
    cJSON
    GIT_REPOSITORY https://github.com/DaveGamble/cJSON.git
    GIT_TAG v1.7.18
)
set(CJSON_OVERRIDE_BUILD_SHARED_LIBS ON CACHE BOOL "" FORCE)
set(CJSON_BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(ENABLE_CJSON_TEST OFF CACHE BOOL "" FORCE)
set(ENABLE_CJSON_INSTALL OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(cJSON)

FetchContent_Declare(
    libuv
    GIT_REPOSITORY https://github.com/libuv/libuv.git
    GIT_TAG v1.50.0
)
set(LIBUV_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(LIBUV_BUILD_BENCH OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(libuv)

# ============================================
# SDK
# ============================================
find_package(NIM REQUIRED COMPONENTS nim)

# ============================================
# Common utilities
# ============================================
add_library(nim_samples_common STATIC
    common/env_loader.c
    common/env_loader.h
    common/event_loop.c
    common/event_loop.h
    common/nim_sample_util.c
    common/nim_sample_util.h
)
target_include_directories(nim_samples_common
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/common
        ${cjson_SOURCE_DIR}
)
target_link_libraries(nim_samples_common PUBLIC uv_a cjson NIM::nim)

# ============================================
# Samples
# ============================================

# --- auth: Login ---
add_executable(login_sample auth/login/login_sample.c)
target_link_libraries(login_sample PRIVATE nim_samples_common)

# --- message: Send/Receive ---
add_executable(send_receive_sample message/send_receive/send_receive_sample.c)
target_link_libraries(send_receive_sample PRIVATE nim_samples_common)

# --- message: Recall Message ---
add_executable(recall_msg_sample message/recall_msg/recall_msg_sample.c)
target_link_libraries(recall_msg_sample PRIVATE nim_samples_common)

# --- message: Send Media (Image/Video) ---
add_executable(send_media_sample message/send_media/send_media_sample.c)
target_link_libraries(send_media_sample PRIVATE nim_samples_common)

# --- friend: Add/Delete Friend ---
add_executable(add_delete_sample friend/add_delete/add_delete_sample.c)
target_link_libraries(add_delete_sample PRIVATE nim_samples_common)

# --- friend: Get Friends / Update Alias ---
add_executable(get_friends_sample friend/get_friends/get_friends_sample.c)
target_link_libraries(get_friends_sample PRIVATE nim_samples_common)

# --- session: Query/Manage Sessions ---
add_executable(query_sessions_sample session/query_sessions/query_sessions_sample.c)
target_link_libraries(query_sessions_sample PRIVATE nim_samples_common)

# --- team: Create/Query/Update/Dismiss Team ---
add_executable(create_team_sample team/create_team/create_team_sample.c)
target_link_libraries(create_team_sample PRIVATE nim_samples_common)

# --- team: Manage Members (invite/kick) ---
add_executable(manage_members_sample team/manage_members/manage_members_sample.c)
target_link_libraries(manage_members_sample PRIVATE nim_samples_common)


# --- user: Blacklist / Mute List Management ---
add_executable(blacklist_mute_sample user/blacklist_mute/blacklist_mute_sample.c)
target_link_libraries(blacklist_mute_sample PRIVATE nim_samples_common)

# --- user: Name Card Management ---
add_executable(name_card_sample user/name_card/name_card_sample.c)
target_link_libraries(name_card_sample PRIVATE nim_samples_common)

# --- nos: Upload/Download File ---
add_executable(upload_download_sample nos/upload_download/upload_download_sample.c)
target_link_libraries(upload_download_sample PRIVATE nim_samples_common)

# --- signaling: Call (Caller) ---
add_executable(signaling_call_sample signaling/call/signaling_call_sample.c)
target_link_libraries(signaling_call_sample PRIVATE nim_samples_common)

# --- signaling: Call (Callee) ---
add_executable(signaling_callee_sample signaling/call/signaling_callee_sample.c)
target_link_libraries(signaling_callee_sample PRIVATE nim_samples_common)


# --- subscribe_event: Publish / Subscribe Event ---
add_executable(publish_subscribe_sample subscribe_event/publish_subscribe/publish_subscribe_sample.c)
target_link_libraries(publish_subscribe_sample PRIVATE nim_samples_common)

# --- subscribe_event: Subscribe Online State (Subscriber) ---
add_executable(subscribe_online_sample subscribe_event/subscribe_online/subscribe_online_sample.c)
target_link_libraries(subscribe_online_sample PRIVATE nim_samples_common)

# --- subscribe_event: Subscribe Online State (Publisher) ---
add_executable(online_publisher_sample subscribe_event/subscribe_online/online_publisher_sample.c)
target_link_libraries(online_publisher_sample PRIVATE nim_samples_common)