#!/bin/bash
# ================================================================
# shortlink 压力测试脚本
# 功能：模拟真实流量，发送 POST 创建短链 + GET 跳转 + 查询统计
# 使用：bash scripts/send_traffic.sh [请求数] [端口号]
# ================================================================

HOST="127.0.0.1"
PORT="${2:-8080}"
BASE_URL="http://${HOST}:${PORT}"
REQUEST_COUNT="${1:-100}"

# 颜色输出
RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
BLUE='\033[0;34m'
NC='\033[0m'

echo -e "${BLUE}==============================================${NC}"
echo -e "${BLUE}  shortlink 流量测试${NC}"
echo -e "${BLUE}  目标：${BASE_URL}${NC}"
echo -e "${BLUE}  请求数：${REQUEST_COUNT} 条创建 + ${REQUEST_COUNT} 条跳转 + ${REQUEST_COUNT} 条查询${NC}"
echo -e "${BLUE}==============================================${NC}"
echo ""

# 检查 curl 是否可用
if ! command -v curl &> /dev/null; then
    echo -e "${RED}错误：未安装 curl${NC}"
    exit 1
fi

# 检查服务器是否可访问
echo -n "检查服务器是否就绪..."
max_retries=30
for i in $(seq 1 $max_retries); do
    if curl -s -o /dev/null --connect-timeout 1 "${BASE_URL}/" 2>/dev/null; then
        echo -e " ${GREEN}已就绪${NC}"
        break
    fi
    if [ "$i" -eq "$max_retries" ]; then
        echo -e " ${RED}超时（服务器未启动或端口不正确）${NC}"
        exit 1
    fi
    sleep 0.5
done

# 创建一个临时文件保存 short_code 列表
CODE_FILE=$(mktemp /tmp/shortlink_codes.XXXXXX)
trap "rm -f '$CODE_FILE'" EXIT

echo ""
echo -e "${GREEN}[1/3] 发送 POST /api/shorten（创建短链）${NC}"
echo "--------------------------------------------------"
success_count=0
fail_count=0

for i in $(seq 1 $REQUEST_COUNT); do
    long_url="https://example.com/page/${i}?t=$(date +%s)"

    # 创建短链，10% 概率带上自定义过期时间
    if [ $((i % 10)) -eq 0 ]; then
        json_body="{\"url\":\"${long_url}\",\"expire_sec\":3600}"
    else
        json_body="{\"url\":\"${long_url}\"}"
    fi

    response=$(curl -s -X POST "${BASE_URL}/api/shorten" \
        -H "Content-Type: application/json" \
        -d "${json_body}" --connect-timeout 2 --max-time 5 2>/dev/null)

    status=$(echo "$response" | grep -o '"code":[0-9]*' | grep -o '[0-9]*')

    if [ "$status" = "0" ]; then
        short_code=$(echo "$response" | grep -o '"short_code":"[^"]*"' | sed 's/"short_code":"//;s/"//')
        if [ -n "$short_code" ]; then
            echo -e "  [${i}/${REQUEST_COUNT}] ${GREEN}✓${NC} ${long_url:0:50} → ${short_code}"
            echo "$short_code" >> "$CODE_FILE"
            ((success_count++))
        else
            echo -e "  [${i}/${REQUEST_COUNT}] ${RED}✗${NC} 响应格式异常：$response"
            ((fail_count++))
        fi
    else
        echo -e "  [${i}/${REQUEST_COUNT}] ${RED}✗${NC} 失败：${response:0:80}"
        ((fail_count++))
    fi
done

echo ""
echo -e "${GREEN}[2/3] 发送 GET /{shortCode}（短链跳转）${NC}"
echo "--------------------------------------------------"
redirect_success=0
redirect_fail=0

while IFS= read -r code; do
    [ -z "$code" ] && continue
    response=$(curl -s -o /dev/null -w "%{http_code}" "${BASE_URL}/${code}" --connect-timeout 2 --max-time 5 2>/dev/null)

    if [ "$response" = "302" ]; then
        ((redirect_success++))
        echo -e "  ${GREEN}✓${NC} GET /${code} → 302"
    elif [ "$response" = "404" ]; then
        echo -e "  ${YELLOW}!${NC} GET /${code} → 404（不存在或已过期）"
        ((redirect_fail++))
    else
        echo -e "  ${RED}✗${NC} GET /${code} → ${response}"
        ((redirect_fail++))
    fi
done < "$CODE_FILE"

echo ""
echo -e "${GREEN}[3/3] 发送 GET /api/stats/{shortCode}（查询统计）${NC}"
echo "--------------------------------------------------"
stats_success=0
stats_fail=0

while IFS= read -r code; do
    [ -z "$code" ] && continue
    response=$(curl -s -o /dev/null -w "%{http_code}" "${BASE_URL}/api/stats/${code}" --connect-timeout 2 --max-time 5 2>/dev/null)

    if [ "$response" = "200" ]; then
        ((stats_success++))
        echo -e "  ${GREEN}✓${NC} GET /api/stats/${code} → 200"
    else
        echo -e "  ${RED}✗${NC} GET /api/stats/${code} → ${response}"
        ((stats_fail++))
    fi
done < "$CODE_FILE"

echo ""
echo -e "${BLUE}==============================================${NC}"
echo -e "${BLUE}  结果汇总${NC}"
echo -e "${BLUE}==============================================${NC}"
echo -e "  创建短链：  ${GREEN}${success_count}${NC} 成功 / ${RED}${fail_count}${NC} 失败"
echo -e "  短链跳转：  ${GREEN}${redirect_success}${NC} 成功 / ${RED}${redirect_fail}${NC} 失败"
echo -e "  查询统计：  ${GREEN}${stats_success}${NC} 成功 / ${RED}${stats_fail}${NC} 失败"
echo -e "  总请求数：  $((success_count + redirect_success + stats_success + fail_count + redirect_fail + stats_fail))"
echo ""

if [ "$fail_count" -gt 0 ]; then
    echo -e "${YELLOW}注意：有部分创建请求失败，请检查服务器日志${NC}"
    exit 1
else
    echo -e "${GREEN}✓ 流量测试完成${NC}"
    exit 0
fi