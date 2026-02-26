# 登录示例

演示 SDK 初始化、登录、查询登录状态、登出的完整流程。这是最基础的示例，建议作为第一个运行的示例来验证凭证配置是否正确。

## 涉及接口

| 接口 | 用途 |
|------|------|
| `nim_client_init` | 初始化 SDK |
| `nim_client_login` | 登录 |
| `nim_client_get_login_state` | 查询当前登录状态 |
| `nim_client_logout` | 登出 |
| `nim_client_cleanup` | 清理 SDK |

## 运行方式

```bash
# 在项目根目录运行（自动加载根目录 .env.local 中的凭证）
./build/login_sample

# 或通过命令行参数
./build/login_sample --appkey YOUR_APPKEY --account YOUR_ACCOUNT --token YOUR_TOKEN
```

## 业务流程

1. 解析参数 + 加载 `.env` 配置
2. 初始化 SDK（`nim_client_init`）
3. 登录（`nim_client_login`），等待登录回调
4. 登录成功后查询登录状态（`nim_client_get_login_state`）
5. 登出并清理 SDK

## 参数说明

| 参数 | 必填 | 说明 |
|------|------|------|
| `--appkey <APPKEY>` | 是 | 应用 AppKey |
| `--account <ACCOUNT>` | 是 | 登录账号 |
| `--token <TOKEN>` | 是 | 登录 Token |
| `--env-dir <DIR>` | 否 | `.env` 文件目录 |
