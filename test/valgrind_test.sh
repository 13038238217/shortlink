#!/bin/bash
# ================================================================
# shortlink Valgrind 内存泄漏检测脚本
# 功能：用 Valgrind 启动服务 → 发送测试流量 → 优雅停止 → 输出报告
# 使用：bash scripts/valgrind_test.sh [请求数]
# ================================================================

PROJECT_DIR="$(cd "$(dirname "$0")/.." && pwd)"
BUILD_DIR="${PROJECT_DIR}/build"
SERVER_BIN="${BUILD_DIR}/bin/main"
LOG_DIR="${BUILD_DIR}/bin"
VALGRIND_LOG="${LOG_DIR}/valgrind_report.log"
TRAFFIC_SCRIPT="${PROJECT_DIR}/scripts/send_traffic.sh"

REQUEST_COUNT="${1:-50}"
PORT="8080"

# 颜色输出
RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
BLUE='\033[0;34m'
NC='\033[0m'

# 记录服务器 PID
SERVER_PID=""

# 清理函数：强制结束服务器
cleanup() {
    if [ -n "$SERVER_PID" ] && kill -0 "$SERVER_PID" 2>/dev/null; then
        echo ""
        echo -e "${YELLOW}正在停止服务器 (PID=${SERVER_PID})...${NC}"
        kill -INT "$SERVER_PID" 2>/dev/null
        # 等待 5 秒让 Valgrind 完成总结
        for i in $(seq 1 10); do
            if ! kill -0 "$SERVER_PID" 2>/dev/null; then
                break
            fi
            sleep 0.5
        done
        # 仍未退出则强制杀掉
        if kill -0 "$SERVER_PID" 2>/dev/null; then
            echo -e "${YELLOW}强制结束进程${NC}"
            kill -9 "$SERVER_PID" 2>/dev/null
            sleep 1
        fi
        echo -e "${GREEN}服务器已停止${NC}"
    fi
}
trap cleanup EXIT INT TERM

echo -e "${BLUE}==============================================${NC}"
echo -e "${BLUE}  shortlink Valgrind 内存泄漏检测${NC}"
echo -e "${BLUE}  项目目录：${PROJECT_DIR}${NC}"
echo -e "${BLUE}  测试请求：${REQUEST_COUNT} 条${NC}"
echo -e "${BLUE}==============================================${NC}"
echo ""

# 前置检查
if [ ! -f "$SERVER_BIN" ]; then
    echo -e "${RED}错误：未找到二进制文件 ${SERVER_BIN}${NC}"
    echo -e "${RED}请先执行：cmake -B build && cmake --build build${NC}"
    exit 1
fi

if ! command -v valgrind &> /dev/null; then
    echo -e "${RED}错误：未安装 valgrind${NC}"
    echo -e "${RED}请执行：sudo apt install valgrind${NC}"
    exit 1
fi

# 清理旧日志
rm -f "$VALGRIND_LOG"

# ================================================================
# 1. 用 Valgrind 启动服务
# ================================================================
echo ""
echo -e "${GREEN}[步骤 1/3] 用 Valgrind 启动服务器...${NC}"
echo "  Valgrind 参数：--leak-check=full --show-leak-kinds=all --track-origins=yes"
echo "  日志文件：${VALGRIND_LOG}"
echo ""

cd "$LOG_DIR"

valgrind --leak-check=full \
         --show-leak-kinds=all \
         --track-origins=yes \
         --log-file="$VALGRIND_LOG" \
         "$SERVER_BIN" &

SERVER_PID=$!
echo "  服务器 PID = ${SERVER_PID}"

# 等待服务器完全启动（监听端口）
echo ""
echo -n "  等待服务就绪..."
for i in $(seq 1 60); do
    if curl -s -o /dev/null --connect-timeout 1 "http://127.0.0.1:${PORT}/" 2>/dev/null; then
        echo -e " ${GREEN}已就绪${NC}"
        break
    fi
    if [ "$i" -eq 60 ]; then
        echo -e " ${RED}超时${NC}"
        # 打印 Valgrind 日志的开头，帮助排查
        echo -e "${YELLOW}Valgrind 输出（前20行）：${NC}"
        head -20 "$VALGRIND_LOG" 2>/dev/null || echo "（无日志）"
        exit 1
    fi
    sleep 0.5
done

# ================================================================
# 2. 发送测试流量
# ================================================================
echo ""
echo -e "${GREEN}[步骤 2/3] 发送测试流量（${REQUEST_COUNT} 条请求）...${NC}"
echo ""

bash "$TRAFFIC_SCRIPT" "$REQUEST_COUNT" "$PORT"
traffic_exit=$?

if [ "$traffic_exit" -ne 0 ]; then
    echo -e "${YELLOW}  流量测试有失败请求，继续检测内存泄漏...${NC}"
fi

# ================================================================
# 3. 优雅停止服务器，等待 Valgrind 输出总结
# ================================================================
echo ""
echo -e "${GREEN}[步骤 3/3] 停止服务器，生成 Valgrind 总结...${NC}"
echo ""

# 发送 SIGINT（Ctrl+C），让事件循环正常退出
kill -INT "$SERVER_PID" 2>/dev/null

# 等待 Valgrind 完成（最长 30 秒）
for i in $(seq 1 60); do
    if ! kill -0 "$SERVER_PID" 2>/dev/null; then
        break
    fi
    printf "."
    sleep 0.5
done

# 清掉临时 PID，避免 cleanup 重复操作
SERVER_PID=""
echo ""

# ================================================================
# 4. 解析 Valgrind 报告
# ================================================================
echo ""
echo -e "${BLUE}==============================================${NC}"
echo -e "${BLUE}  Valgrind 检测结果${NC}"
echo -e "${BLUE}==============================================${NC}"
echo ""

if [ ! -f "$VALGRIND_LOG" ]; then
    echo -e "${RED}错误：未生成 Valgrind 报告${NC}"
    exit 1
fi

# 提取 LEAK SUMMARY 和 ERROR SUMMARY
echo -e "${GREEN}--- 泄漏总结 (LEAK SUMMARY) ---${NC}"
grep -A 5 "LEAK SUMMARY" "$VALGRIND_LOG" 2>/dev/null || echo "  （未找到 LEAK SUMMARY）"

echo ""
echo -e "${GREEN}--- 错误总结 (ERROR SUMMARY) ---${NC}"
grep "ERROR SUMMARY" "$VALGRIND_LOG" 2>/dev/null || echo "  （未找到 ERROR SUMMARY）"

echo ""

# 提取 definitely lost（真正的内存泄漏）
def_lost=$(grep "definitely lost" "$VALGRIND_LOG" 2>/dev/null | grep -o '[0-9,]* bytes in [0-9,]* blocks' | head -1)
cond_error=$(grep -c "Conditional jump or move depends on uninitialised" "$VALGRIND_LOG" 2>/dev/null || echo 0)
invalid_read=$(grep -c "Invalid read" "$VALGRIND_LOG" 2>/dev/null || echo 0)
invalid_write=$(grep -c "Invalid write" "$VALGRIND_LOG" 2>/dev/null || echo 0)

echo ""
echo -e "${BLUE}==============================================${NC}"
echo -e "${BLUE}  关键指标${NC}"
echo -e "${BLUE}==============================================${NC}"
printf "  definitely lost:  "
if echo "$def_lost" | grep -q "^0 bytes"; then
    echo -e "${GREEN}无（${def_lost}）${NC}"
else
    echo -e "${RED}${def_lost}${NC}"
fi
printf "  未初始化变量使用:  "
if [ "$cond_error" -eq 0 ]; then
    echo -e "${GREEN}0 处${NC}"
else
    echo -e "${RED}${cond_error} 处${NC}"
fi
printf "  Invalid read/write: "
if [ "$invalid_read" -eq 0 ] && [ "$invalid_write" -eq 0 ]; then
    echo -e "${GREEN}0 处${NC}"
else
    echo -e "${RED}Invalid read=${invalid_read}, Invalid write=${invalid_write}${NC}"
fi

echo ""
echo -e "${BLUE}==============================================${NC}"
echo -e "  完整报告文件：${VALGRIND_LOG}"
echo -e "${BLUE}==============================================${NC}"

# 判断是否存在真正问题
has_real_issue=false
if echo "$def_lost" | grep -q "^0 bytes"; then
    true
else
    has_real_issue=true
fi
if [ "$cond_error" -gt 0 ] || [ "$invalid_read" -gt 0 ] || [ "$invalid_write" -gt 0 ]; then
    has_real_issue=true
fi

if $has_real_issue; then
    echo ""
    echo -e "${RED}⚠ 发现真正的内存问题！请查看完整报告进行定位。${NC}"
    exit 1
else
    echo ""
    echo -e "${GREEN}✓ 未发现真正的内存泄漏或未初始化变量问题${NC}"
    echo -e "${YELLOW}  （可能存在 still reachable / possibly lost，通常是第三方库的全局资源，不影响功能）${NC}"
    exit 0
fi