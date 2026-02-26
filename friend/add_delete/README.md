# 添加/删除好友示例

演示如何使用 NIM SDK 进行好友关系管理。登录成功后，注册好友变更通知回调，直接添加指定用户为好友，获取该好友的资料并打印，然后删除好友。

## 涉及接口

| 接口 | 用途 |
|------|------|
| `nim_friend_reg_changed_cb` | 注册好友变更通知回调 |
| `nim_friend_request` | 添加好友（直接添加模式） |
| `nim_friend_get_profile` | 获取好友资料 |
| `nim_friend_delete` | 删除好友 |

## 运行方式

```bash
# 在项目根目录运行（自动加载根目录 .env.local 中的凭证）
./build/add_delete_sample

# 或通过命令行指定目标账号
./build/add_delete_sample --assist-account TARGET_ACCOUNT
```

## 业务流程

1. 注册好友变更通知回调
2. 直接添加目标账号为好友（`kNIMVerifyTypeAdd`）
3. 添加成功后获取该好友的资料（accid、flag、alias 等）
4. 删除该好友
5. 登出并清理 SDK

## 参数说明

| 参数 | 必填 | 说明 |
|------|------|------|
| `--appkey <APPKEY>` | 是 | 应用 AppKey |
| `--account <ACCOUNT>` | 是 | 登录账号 |
| `--token <TOKEN>` | 是 | 登录 Token |
| `--assist-account <ACCOUNT>` | 是 | 目标好友账号 |
| `--env-dir <DIR>` | 否 | `.env` 文件目录 |
