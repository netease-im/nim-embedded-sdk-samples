# NOS 云存储上传/下载示例

演示如何使用 NIM SDK 的 NOS 云存储服务进行文件上传和下载。登录成功后，先将本地文件上传至 NOS 云端获取 URL，再通过该 URL 下载文件到本地指定路径，展示完整的文件上传/下载流程。

## 涉及接口

| 接口 | 用途 |
|------|------|
| `nim_nos_init_config` | 初始化 NOS 场景标签配置 |
| `nim_nos_reg_upload_cb` | 注册全局上传回调 |
| `nim_nos_reg_download_cb` | 注册全局下载回调 |
| `nim_nos_upload2` | 上传文件（带场景标签） |
| `nim_nos_download` | 通过 URL 下载文件 |

## 运行方式

```bash
# 在项目根目录运行（自动加载根目录 .env.local 中的凭证）

# 仅上传
./build/upload_download_sample --file /path/to/file.txt

# 上传 + 下载
./build/upload_download_sample --file /path/to/file.txt --download-path /path/to/save.txt
```

## 业务流程

1. 注册全局上传/下载回调
2. 初始化 NOS 场景标签配置（设置资源存活时间 7 天）
3. 上传本地文件到 NOS 云端（显示上传进度）
4. 上传成功后获取文件 URL
5. 如果指定了 `--download-path`，通过 URL 下载文件到本地（显示下载进度）
6. 登出并清理 SDK

## 参数说明

| 参数 | 必填 | 说明 |
|------|------|------|
| `--appkey <APPKEY>` | 是 | 应用 AppKey |
| `--account <ACCOUNT>` | 是 | 登录账号 |
| `--token <TOKEN>` | 是 | 登录 Token |
| `--file <PATH>` | 是 | 要上传的本地文件路径（UTF-8） |
| `--download-path <PATH>` | 否 | 下载保存路径，不指定则仅上传 |
| `--env-dir <DIR>` | 否 | `.env` 文件目录 |
