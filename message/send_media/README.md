# 发送图片/视频消息示例

演示如何使用 NIM SDK 发送 P2P 图片或视频消息。登录成功后，注册消息接收回调和发送回执回调，构造带本地文件路径的图片/视频消息并发送，展示上传进度与发送结果，等待可能的回复消息后登出。

## 涉及接口

| 接口 | 用途 |
|------|------|
| `nim_talk_reg_ack_cb` | 注册发送消息回执回调 |
| `nim_talk_reg_receive_cb` | 注册接收消息回调 |
| `nim_talk_send_msg` | 发送消息（自动上传本地资源至 NOS 云端） |
| `nim_tool_get_uuid` | 生成消息客户端 ID |
| `nim_global_free_buf` | 释放 SDK 内部分配的内存 |

## 运行方式

```bash
# 在项目根目录运行（自动加载根目录 .env.local 中的凭证）

# 发送图片消息（自动识别文件类型）
./build/send_media_sample --assist-account TARGET_ACCOUNT --file /path/to/image.jpg

# 发送视频消息（自动识别文件类型）
./build/send_media_sample --assist-account TARGET_ACCOUNT --file /path/to/video.mp4

# 手动指定媒体类型
./build/send_media_sample --assist-account TARGET_ACCOUNT --file /path/to/file --type image
./build/send_media_sample --assist-account TARGET_ACCOUNT --file /path/to/file --type video
```

## 业务流程

```mermaid
sequenceDiagram
    participant App as 示例程序
    participant SDK as NIM SDK
    participant NOS as NOS 云存储
    participant Server as 云信服务器

    App->>SDK: nim_talk_reg_ack_cb() 注册发送回执
    App->>SDK: nim_talk_reg_receive_cb() 注册接收回调
    App->>SDK: nim_talk_send_msg(msg_json, prg_cb)
    SDK->>NOS: 自动上传本地文件
    NOS-->>SDK: 上传进度回调
    SDK-->>App: on_upload_progress(uploaded, total)
    NOS-->>SDK: 上传完成，返回 URL
    SDK->>Server: 发送消息（附件 URL 已填充）
    Server-->>SDK: 发送回执
    SDK-->>App: on_send_ack(rescode=200)
    App->>App: 等待 5 秒接收回复
    App->>SDK: nim_client_logout()
```

1. 注册消息发送回执回调和接收消息回调
2. 根据文件扩展名自动检测媒体类型（或使用 `--type` 手动指定）
3. 构造图片/视频消息 JSON，包含本地文件路径和附件元数据
4. 调用 `nim_talk_send_msg` 发送消息，SDK 自动上传文件至 NOS 云端
5. 上传过程中显示进度百分比
6. 收到发送回执后等待 5 秒（等待可能的回复消息）
7. 登出并清理 SDK

## 消息类型与附件参数

### 图片消息 (`msg_type = 1`)

附件参数（`msg_attach` JSON 字段）：

| 字段 | 键名常量 | 类型 | 说明 |
|------|---------|------|------|
| `w` | `kNIMImgMsgKeyWidth` | int | 图片宽度（发送方必填） |
| `h` | `kNIMImgMsgKeyHeight` | int | 图片高度（发送方必填） |
| `name` | `kNIMImgMsgKeyDisplayName` | string | 显示文件名（选填） |
| `md5` | `kNIMImgMsgKeyMd5` | string | 资源 MD5（选填） |
| `size` | `kNIMImgMsgKeySize` | long | 资源大小 KB（选填） |
| `url` | `kNIMImgMsgKeyUrl` | string | 资源 URL（SDK 自动填写，发送方不填） |

### 视频消息 (`msg_type = 3`)

附件参数（`msg_attach` JSON 字段）：

| 字段 | 键名常量 | 类型 | 说明 |
|------|---------|------|------|
| `dur` | `kNIMVideoMsgKeyDuration` | int | 时长毫秒（发送方必填） |
| `w` | `kNIMVideoMsgKeyWidth` | int | 画面宽度（发送方必填） |
| `h` | `kNIMVideoMsgKeyHeight` | int | 画面高度（发送方必填） |
| `name` | `kNIMVideoMsgKeyDisplayName` | string | 显示文件名（选填） |
| `md5` | `kNIMVideoMsgKeyMd5` | string | 资源 MD5（选填） |
| `size` | `kNIMVideoMsgKeySize` | long | 资源大小 KB（选填） |
| `url` | `kNIMVideoMsgKeyUrl` | string | 资源 URL（SDK 自动填写，发送方不填） |

## 参数说明

| 参数 | 必填 | 说明 |
|------|------|------|
| `--appkey <APPKEY>` | 是 | 应用 AppKey |
| `--account <ACCOUNT>` | 是 | 发送方账号 |
| `--token <TOKEN>` | 是 | 登录 Token |
| `--assist-account <ACCOUNT>` | 是 | 接收方账号（需与发送方不同） |
| `--file <PATH>` | 是 | 本地媒体文件路径（UTF-8） |
| `--type <TYPE>` | 否 | 媒体类型：`image` 或 `video`，默认根据扩展名自动检测 |
| `--env-dir <DIR>` | 否 | `.env` 文件目录 |

## 支持的文件扩展名

| 类型 | 扩展名 |
|------|--------|
| 图片 | `.jpg` `.jpeg` `.png` `.gif` `.bmp` |
| 视频 | `.mp4` `.avi` `.mov` `.mkv` `.wmv` |

如果文件扩展名不在上述列表中，请使用 `--type` 参数手动指定。
