# 获取好友列表 / 更新备注示例

演示如何使用 NIM SDK 获取缓存好友列表、更新好友备注名、查询好友关系。

## 涉及接口

| 接口 | 用途 |
|------|------|
| `nim_friend_get_list` | 获取缓存好友列表 |
| `nim_friend_update` | 更新好友资料（备注名） |
| `nim_friend_query_friendship_block` | 查询好友关系（同步接口） |

## 运行方式

```bash
# 在项目根目录运行（自动加载根目录 .env.local 中的凭证）
./build/get_friends_sample

# 自定义备注名
./build/get_friends_sample --assist-account TARGET_ACCOUNT --alias "我的好友"
```

## 业务流程

1. 获取本地缓存的好友列表并打印
2. 更新目标好友的备注名
3. 使用同步接口查询与目标账号的好友关系
4. 登出并清理 SDK

## 参数说明

| 参数 | 必填 | 说明 |
|------|------|------|
| `--appkey <APPKEY>` | 是 | 应用 AppKey |
| `--account <ACCOUNT>` | 是 | 登录账号 |
| `--token <TOKEN>` | 是 | 登录 Token |
| `--assist-account <ACCOUNT>` | 是 | 目标好友账号 |
| `--alias <ALIAS>` | 否 | 要设置的备注名，默认 `"My Best Friend"` |
| `--env-dir <DIR>` | 否 | `.env` 文件目录 |
