# 群组生命周期管理示例

演示群组的完整生命周期管理。登录成功后，创建一个普通群组（包含辅助账号），查询群信息并打印，更新群名称，查询群成员列表，查询我的所有群，最后解散群组。

## 涉及接口

| 接口 | 用途 |
|------|------|
| `nim_team_reg_team_event_cb` | 注册群通知回调 |
| `nim_team_create_team_async` | 创建群组 |
| `nim_team_query_team_info_async` | 查询群信息 |
| `nim_team_update_team_info_async` | 更新群信息（群名称） |
| `nim_team_query_team_members_async` | 查询群成员 |
| `nim_team_query_all_my_teams_async` | 查询我的所有群 |
| `nim_team_dismiss_async` | 解散群 |

## 运行方式

```bash
# 在项目根目录运行（自动加载根目录 .env.local 中的凭证）
./build/create_team_sample

# 或通过命令行指定目标账号
./build/create_team_sample --assist-account TARGET_ACCOUNT
```

## 业务流程

1. 注册群事件通知回调
2. 创建普通群组，邀请辅助账号加入
3. 查询群信息（群名、类型、创建者、成员数等）
4. 更新群名称为 `"Updated Sample Team"`
5. 查询群成员列表（成员 accid、角色类型、群昵称等）
6. 查询我加入的所有群
7. 解散群组
8. 登出并清理 SDK

## 参数说明

| 参数 | 必填 | 说明 |
|------|------|------|
| `--appkey <APPKEY>` | 是 | 应用 AppKey |
| `--account <ACCOUNT>` | 是 | 登录账号（群创建者） |
| `--token <TOKEN>` | 是 | 登录 Token |
| `--assist-account <ACCOUNT>` | 是 | 邀请加入群的目标账号 |
| `--env-dir <DIR>` | 否 | `.env` 文件目录 |
