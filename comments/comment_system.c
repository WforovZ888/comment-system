#include <stdio.h>   // 用于输入输出（printf, fgets等）
#include <stdlib.h>  // 用于动态内存分配（malloc, free, realloc, strtol）
#include <string.h>  // 用于字符串操作（strncpy, strcmp, strlen, strcspn等）
#include <time.h>    // 用于时间戳生成与格式化（time, localtime, strftime）

#define MAX_CONTENT_LEN 512      // 评论内容最大长度
#define MAX_AUTHOR_LEN 64        // 作者名称最大长度
#define MAX_DEPTH 3              // 最大嵌套深度（主评论为0层，最多支持3层回复）
#define INIT_CHILDREN_CAPACITY 4 // 初始子节点/主评论数组容量
#define MAX_SEARCH_RESULTS 100   // 单棵评论树按作者查找的最大结果数
#define INPUT_BUF_SIZE 64        // 整数输入行缓冲区大小
#define TIME_BUF_SIZE 32         // 格式化时间缓冲区大小

// ============================================================
// 数据结构定义
// ============================================================

// 评论节点结构体（多叉树节点）
typedef struct CommentNode {
    int id;                        // 评论ID（唯一标识）
    char content[MAX_CONTENT_LEN]; // 评论内容
    char author[MAX_AUTHOR_LEN];   // 作者名称
    time_t timestamp;              // 时间戳
    int likeCount;                 // 点赞数

    // 树结构部分
    struct CommentNode* parent;    // 父节点指针（NULL表示主评论）
    struct CommentNode** children; // 子节点数组（动态分配）
    int childCount;                // 当前子节点数量
    int childCapacity;             // 子节点数组容量
    int depth;                     // 嵌套深度（0表示主评论）
} CommentNode;

// 评论系统结构体（管理所有评论树构成的森林）
typedef struct {
    CommentNode** rootComments; // 主评论数组（森林）
    int rootCount;              // 主评论数量
    int rootCapacity;           // 主评论数组容量
    int nextId;                 // 下一个可用的评论ID
} CommentSystem;

// ============================================================
// 函数声明
// ============================================================

// 树的基本操作
CommentNode* createCommentNode(int id, const char* content, const char* author);
int addReply(CommentNode* parent, CommentNode* reply);
void initCommentSystem(CommentSystem* system);
int addRootComment(CommentSystem* system, CommentNode* comment);
void destroyCommentSystem(CommentSystem* system);

// 树的遍历操作
void displayComment(CommentNode* node, int indent);
void postOrderTraverse(CommentNode* node, void (*visit)(CommentNode*));
void displayAllComments(CommentSystem* system);

// 查找操作
CommentNode* findCommentById(CommentNode* root, int id);
CommentNode* findCommentInSystem(CommentSystem* system, int id);
void findCommentsByAuthor(CommentNode* root, const char* author,
                          CommentNode** results, int* count, int maxResults);

// 删除操作
void removeFromParent(CommentNode* parent, CommentNode* child);
void deleteComment(CommentNode* node);
int deleteCommentFromSystem(CommentSystem* system, int id);

// 统计和辅助功能
int countAllComments(CommentNode* root);
int countTotalComments(CommentSystem* system);
int getTreeDepth(CommentNode* root);
void likeComment(CommentNode* comment);
void formatTimestamp(time_t ts, char* buffer, size_t size);
int readLine(char* buffer, size_t size);
int readInt(int* value);
int inputCommentInfo(char* content, char* author);

// 菜单系统
void showMainMenu(void);
void showSearchMenu(void);

// ============================================================
// 树的基本操作实现
// ============================================================

// 创建新的评论节点
CommentNode* createCommentNode(int id, const char* content, const char* author) {
    CommentNode* node = (CommentNode*)malloc(sizeof(CommentNode));
    if (node == NULL) {
        printf("内存分配失败！\n");
        return NULL;
    }

    // 初始化基本字段（使用 strncpy 防止缓冲区溢出）
    node->id = id;
    strncpy(node->content, content != NULL ? content : "", MAX_CONTENT_LEN - 1);
    node->content[MAX_CONTENT_LEN - 1] = '\0';
    strncpy(node->author, author != NULL ? author : "", MAX_AUTHOR_LEN - 1);
    node->author[MAX_AUTHOR_LEN - 1] = '\0';
    node->timestamp = time(NULL);
    node->likeCount = 0;

    // 初始化树结构字段
    node->parent = NULL;
    node->children = NULL;
    node->childCount = 0;
    node->childCapacity = 0;
    node->depth = 0;

    return node;
}

// 添加回复（建立父子关系）
int addReply(CommentNode* parent, CommentNode* reply) {
    if (parent == NULL || reply == NULL) {
        printf("父评论或回复节点无效！\n");
        return 0;
    }

    // 检查深度限制（主评论深度为0，最多允许3层回复，即 depth <= MAX_DEPTH）
    if (parent->depth >= MAX_DEPTH) {
        printf("超过最大嵌套深度（%d层）！无法添加回复。\n", MAX_DEPTH);
        return 0;
    }

    // 检查是否需要扩展子节点数组
    if (parent->childCount >= parent->childCapacity) {
        int newCapacity = (parent->childCapacity == 0)
                              ? INIT_CHILDREN_CAPACITY
                              : parent->childCapacity * 2;

        CommentNode** newChildren = (CommentNode**)realloc(
            parent->children,
            (size_t)newCapacity * sizeof(CommentNode*)
        );

        if (newChildren == NULL) {
            printf("内存扩展失败！\n");
            return 0;
        }

        parent->children = newChildren;
        parent->childCapacity = newCapacity;
    }

    // 建立父子关系并更新嵌套深度
    parent->children[parent->childCount] = reply;
    reply->parent = parent;
    reply->depth = parent->depth + 1;
    parent->childCount++;

    printf("回复添加成功！(ID: %d)\n", reply->id);
    return 1;
}

// 初始化评论系统
void initCommentSystem(CommentSystem* system) {
    if (system == NULL) return;
    system->rootComments = NULL;
    system->rootCount = 0;
    system->rootCapacity = 0;
    system->nextId = 1;
}

// 添加主评论
int addRootComment(CommentSystem* system, CommentNode* comment) {
    if (system == NULL || comment == NULL) {
        printf("评论系统或评论节点无效！\n");
        return 0;
    }

    // 检查是否需要扩展主评论数组
    if (system->rootCount >= system->rootCapacity) {
        int newCapacity = (system->rootCapacity == 0)
                              ? INIT_CHILDREN_CAPACITY
                              : system->rootCapacity * 2;

        CommentNode** newRoots = (CommentNode**)realloc(
            system->rootComments,
            (size_t)newCapacity * sizeof(CommentNode*)
        );

        if (newRoots == NULL) {
            printf("内存扩展失败！\n");
            return 0;
        }

        system->rootComments = newRoots;
        system->rootCapacity = newCapacity;
    }

    // 确保为主评论（根节点）
    comment->parent = NULL;
    comment->depth = 0;

    // 添加到主评论数组
    system->rootComments[system->rootCount] = comment;
    system->rootCount++;

    printf("主评论添加成功！(ID: %d)\n", comment->id);
    return 1;
}

// 释放整个评论系统占用的内存
void destroyCommentSystem(CommentSystem* system) {
    if (system == NULL) return;

    for (int i = 0; i < system->rootCount; i++) {
        deleteComment(system->rootComments[i]);
    }
    if (system->rootComments != NULL) {
        free(system->rootComments);
    }

    system->rootComments = NULL;
    system->rootCount = 0;
    system->rootCapacity = 0;
}

// ============================================================
// 树的遍历实现
// ============================================================

// 格式化时间戳为可读字符串
void formatTimestamp(time_t ts, char* buffer, size_t size) {
    struct tm* tmInfo = localtime(&ts);
    if (tmInfo != NULL) {
        strftime(buffer, size, "%Y-%m-%d %H:%M:%S", tmInfo);
    } else if (size > 0) {
        buffer[0] = '\0';
    }
}

// 前序遍历：先显示当前评论，再递归显示所有子评论
void displayComment(CommentNode* node, int indent) {
    if (node == NULL) return;

    // 打印缩进（表示层级）
    for (int i = 0; i < indent; i++) {
        printf("  ");
    }
    if (indent > 0) {
        printf("└─ ");
    }

    char timeStr[TIME_BUF_SIZE];
    formatTimestamp(node->timestamp, timeStr, sizeof(timeStr));

    // 显示评论内容
    printf("[%s] %s (点赞: %d, ID: %d, 时间: %s)\n",
           node->author,
           node->content,
           node->likeCount,
           node->id,
           timeStr);

    // 递归显示所有子评论
    for (int i = 0; i < node->childCount; i++) {
        displayComment(node->children[i], indent + 1);
    }
}

// 后序遍历：先处理所有子节点，再处理当前节点
void postOrderTraverse(CommentNode* node, void (*visit)(CommentNode*)) {
    if (node == NULL || visit == NULL) return;

    // 先遍历所有子节点
    for (int i = 0; i < node->childCount; i++) {
        postOrderTraverse(node->children[i], visit);
    }

    // 再处理当前节点
    visit(node);
}

// 显示所有主评论及其回复
void displayAllComments(CommentSystem* system) {
    if (system == NULL || system->rootCount == 0) {
        printf("暂无评论！\n");
        return;
    }

    printf("\n========== 评论列表 ==========\n");
    for (int i = 0; i < system->rootCount; i++) {
        printf("\n--- 主评论 %d ---\n", i + 1);
        displayComment(system->rootComments[i], 0);
    }
    printf("\n==============================\n\n");
}

// ============================================================
// 查找操作实现
// ============================================================

// 深度优先搜索（DFS）：根据ID在子树中查找评论
CommentNode* findCommentById(CommentNode* root, int id) {
    if (root == NULL) return NULL;

    // 当前节点匹配，直接返回
    if (root->id == id) {
        return root;
    }

    // 在子树中递归查找
    for (int i = 0; i < root->childCount; i++) {
        CommentNode* found = findCommentById(root->children[i], id);
        if (found != NULL) {
            return found;
        }
    }

    return NULL;
}

// 在整个评论系统中根据ID查找评论
CommentNode* findCommentInSystem(CommentSystem* system, int id) {
    if (system == NULL) return NULL;

    for (int i = 0; i < system->rootCount; i++) {
        CommentNode* found = findCommentById(system->rootComments[i], id);
        if (found != NULL) {
            return found;
        }
    }
    return NULL;
}

// 根据作者名称查找子树中的所有评论
void findCommentsByAuthor(CommentNode* root, const char* author,
                          CommentNode** results, int* count, int maxResults) {
    if (root == NULL || author == NULL || results == NULL || count == NULL) {
        return;
    }
    if (*count >= maxResults) return;

    // 当前节点作者匹配，添加到结果数组
    if (strcmp(root->author, author) == 0) {
        results[*count] = root;
        (*count)++;
    }

    // 递归查找所有子树
    for (int i = 0; i < root->childCount; i++) {
        findCommentsByAuthor(root->children[i], author, results, count, maxResults);
    }
}

// ============================================================
// 删除操作实现
// ============================================================

// 从父节点的子节点数组中移除指定子节点
void removeFromParent(CommentNode* parent, CommentNode* child) {
    if (parent == NULL || child == NULL) return;

    // 查找子节点在数组中的位置
    int index = -1;
    for (int i = 0; i < parent->childCount; i++) {
        if (parent->children[i] == child) {
            index = i;
            break;
        }
    }

    if (index == -1) {
        printf("未找到子节点！\n");
        return;
    }

    // 将后面的元素前移一位
    for (int i = index; i < parent->childCount - 1; i++) {
        parent->children[i] = parent->children[i + 1];
    }

    parent->childCount--;
}

// 删除评论及其所有子评论（后序遍历级联删除）
void deleteComment(CommentNode* node) {
    if (node == NULL) return;

    // 从后往前递归删除所有子评论，避免数组元素前移影响遍历索引
    for (int i = node->childCount - 1; i >= 0; i--) {
        deleteComment(node->children[i]);
    }

    // 若有父节点，从父节点的子节点数组中移除自身
    if (node->parent != NULL) {
        removeFromParent(node->parent, node);
    }

    // 释放子节点数组内存
    if (node->children != NULL) {
        free(node->children);
        node->children = NULL;
    }

    // 释放节点本身
    free(node);
}

// 从系统中删除指定ID的评论
int deleteCommentFromSystem(CommentSystem* system, int id) {
    if (system == NULL) return 0;

    // 查找目标评论
    CommentNode* target = findCommentInSystem(system, id);
    if (target == NULL) {
        printf("未找到ID为 %d 的评论！\n", id);
        return 0;
    }

    // 如果是主评论，先从系统的主评论数组中移除
    if (target->parent == NULL) {
        for (int i = 0; i < system->rootCount; i++) {
            if (system->rootComments[i] == target) {
                for (int j = i; j < system->rootCount - 1; j++) {
                    system->rootComments[j] = system->rootComments[j + 1];
                }
                system->rootCount--;
                break;
            }
        }
    }

    // 级联删除该评论及其所有子评论
    deleteComment(target);

    printf("评论 %d 及其所有回复已删除！\n", id);
    return 1;
}

// ============================================================
// 统计和辅助功能实现
// ============================================================

// 统计某个评论及其所有子评论的总数
int countAllComments(CommentNode* root) {
    if (root == NULL) return 0;

    int count = 1; // 当前节点
    for (int i = 0; i < root->childCount; i++) {
        count += countAllComments(root->children[i]);
    }
    return count;
}

// 统计系统中的总评论数
int countTotalComments(CommentSystem* system) {
    if (system == NULL) return 0;

    int total = 0;
    for (int i = 0; i < system->rootCount; i++) {
        total += countAllComments(system->rootComments[i]);
    }
    return total;
}

// 计算评论树的最大深度（空树为0，仅有主评论为1）
int getTreeDepth(CommentNode* root) {
    if (root == NULL) return 0;
    if (root->childCount == 0) return 1;

    int maxChildDepth = 0;
    for (int i = 0; i < root->childCount; i++) {
        int childDepth = getTreeDepth(root->children[i]);
        if (childDepth > maxChildDepth) {
            maxChildDepth = childDepth;
        }
    }

    return 1 + maxChildDepth;
}

// 给评论点赞
void likeComment(CommentNode* comment) {
    if (comment == NULL) {
        printf("评论不存在！\n");
        return;
    }

    comment->likeCount++;
    printf("评论 %d 点赞成功！当前点赞数：%d\n", comment->id, comment->likeCount);
}

// 安全读取一行字符串（去除换行符，并丢弃超出缓冲区长度的多余字符）
int readLine(char* buffer, size_t size) {
    if (fgets(buffer, (int)size, stdin) == NULL) {
        return 0;
    }

    size_t len = strlen(buffer);
    if (len > 0 && buffer[len - 1] == '\n') {
        buffer[len - 1] = '\0';
        if (len > 1 && buffer[len - 2] == '\r') {
            buffer[len - 2] = '\0';
        }
    } else {
        // 清理该行剩余的未读取字符
        int ch;
        while ((ch = getchar()) != '\n' && ch != EOF) {
        }
    }
    return 1;
}

// 安全读取一个整数（返回 1 表示成功，0 表示格式无效，-1 表示遇到 EOF）
int readInt(int* value) {
    char buf[INPUT_BUF_SIZE];
    if (!readLine(buf, sizeof(buf))) {
        return -1;
    }

    char* endPtr = NULL;
    long parsed = strtol(buf, &endPtr, 10);
    if (endPtr == buf) {
        return 0;
    }
    while (*endPtr == ' ' || *endPtr == '\t') {
        endPtr++;
    }
    if (*endPtr != '\0') {
        return 0;
    }

    *value = (int)parsed;
    return 1;
}

// 输入评论信息
int inputCommentInfo(char* content, char* author) {
    printf("请输入评论内容：");
    if (!readLine(content, MAX_CONTENT_LEN)) {
        return 0;
    }

    printf("请输入作者名称：");
    if (!readLine(author, MAX_AUTHOR_LEN)) {
        return 0;
    }

    return 1;
}

// ============================================================
// 菜单系统实现
// ============================================================

// 显示主菜单
void showMainMenu(void) {
    printf("\n========== 评论系统 ==========\n");
    printf("1. 添加主评论\n");
    printf("2. 添加回复\n");
    printf("3. 显示所有评论\n");
    printf("4. 查找评论\n");
    printf("5. 删除评论\n");
    printf("6. 点赞评论\n");
    printf("7. 统计信息\n");
    printf("0. 退出程序\n");
    printf("================================\n");
    printf("请选择操作：");
}

// 显示查找子菜单
void showSearchMenu(void) {
    printf("\n========== 查找评论 ==========\n");
    printf("1. 根据ID查找\n");
    printf("2. 根据作者查找\n");
    printf("0. 返回主菜单\n");
    printf("================================\n");
    printf("请选择操作：");
}

// ============================================================
// 主程序入口
// ============================================================

int main(void) {
    CommentSystem system;
    initCommentSystem(&system);

    int choice = 0;
    int subChoice = 0;
    int commentId = 0;
    int parentId = 0;
    char content[MAX_CONTENT_LEN];
    char author[MAX_AUTHOR_LEN];

    printf("欢迎使用模拟抖音评论系统！\n");

    while (1) {
        showMainMenu();
        int readStatus = readInt(&choice);
        if (readStatus == -1) {
            printf("\n输入结束，程序退出。\n");
            destroyCommentSystem(&system);
            return 0;
        }
        if (readStatus == 0) {
            printf("输入格式无效，请输入数字选项！\n");
            continue;
        }

        switch (choice) {
            case 1: { // 添加主评论
                if (!inputCommentInfo(content, author)) {
                    break;
                }
                CommentNode* newComment = createCommentNode(
                    system.nextId, content, author
                );
                if (newComment != NULL) {
                    if (addRootComment(&system, newComment)) {
                        system.nextId++;
                    } else {
                        free(newComment);
                    }
                }
                break;
            }

            case 2: { // 添加回复
                printf("请输入父评论ID：");
                if (readInt(&parentId) != 1) {
                    printf("无效的评论ID！\n");
                    break;
                }

                CommentNode* parent = findCommentInSystem(&system, parentId);
                if (parent == NULL) {
                    printf("未找到ID为 %d 的评论！\n", parentId);
                    break;
                }

                if (parent->depth >= MAX_DEPTH) {
                    printf("超过最大嵌套深度（%d层）！无法添加回复。\n", MAX_DEPTH);
                    break;
                }

                if (!inputCommentInfo(content, author)) {
                    break;
                }

                CommentNode* newReply = createCommentNode(
                    system.nextId, content, author
                );
                if (newReply != NULL) {
                    if (addReply(parent, newReply)) {
                        system.nextId++;
                    } else {
                        free(newReply);
                    }
                }
                break;
            }

            case 3: { // 显示所有评论
                displayAllComments(&system);
                break;
            }

            case 4: { // 查找评论
                int searching = 1;
                while (searching) {
                    showSearchMenu();
                    int subStatus = readInt(&subChoice);
                    if (subStatus == -1) {
                        searching = 0;
                        break;
                    }
                    if (subStatus == 0) {
                        printf("输入格式无效，请输入数字选项！\n");
                        continue;
                    }

                    switch (subChoice) {
                        case 1: { // 根据ID查找
                            printf("请输入评论ID：");
                            if (readInt(&commentId) != 1) {
                                printf("无效的评论ID！\n");
                                break;
                            }

                            CommentNode* found = findCommentInSystem(&system, commentId);
                            if (found != NULL) {
                                printf("\n找到评论：\n");
                                displayComment(found, 0);
                            } else {
                                printf("未找到ID为 %d 的评论！\n", commentId);
                            }
                            break;
                        }

                        case 2: { // 根据作者查找
                            printf("请输入作者名称：");
                            if (!readLine(author, MAX_AUTHOR_LEN)) {
                                break;
                            }

                            printf("\n作者 [%s] 的所有评论：\n", author);
                            int totalFound = 0;
                            for (int i = 0; i < system.rootCount; i++) {
                                CommentNode* results[MAX_SEARCH_RESULTS];
                                int count = 0;
                                findCommentsByAuthor(
                                    system.rootComments[i],
                                    author,
                                    results,
                                    &count,
                                    MAX_SEARCH_RESULTS
                                );

                                for (int j = 0; j < count; j++) {
                                    displayComment(results[j], 0);
                                    printf("\n");
                                    totalFound++;
                                }
                            }
                            if (totalFound == 0) {
                                printf("未找到作者 [%s] 的评论！\n", author);
                            }
                            break;
                        }

                        case 0: {
                            searching = 0;
                            break;
                        }

                        default: {
                            printf("无效的选择，请重新输入！\n");
                            break;
                        }
                    }
                }
                break;
            }

            case 5: { // 删除评论
                printf("请输入要删除的评论ID：");
                if (readInt(&commentId) != 1) {
                    printf("无效的评论ID！\n");
                    break;
                }
                deleteCommentFromSystem(&system, commentId);
                break;
            }

            case 6: { // 点赞评论
                printf("请输入要点赞的评论ID：");
                if (readInt(&commentId) != 1) {
                    printf("无效的评论ID！\n");
                    break;
                }

                CommentNode* target = findCommentInSystem(&system, commentId);
                if (target != NULL) {
                    likeComment(target);
                } else {
                    printf("未找到ID为 %d 的评论！\n", commentId);
                }
                break;
            }

            case 7: { // 统计信息
                int totalComments = countTotalComments(&system);
                int maxDepth = 0;
                for (int i = 0; i < system.rootCount; i++) {
                    int depth = getTreeDepth(system.rootComments[i]);
                    if (depth > maxDepth) {
                        maxDepth = depth;
                    }
                }

                printf("\n========== 统计信息 ==========\n");
                printf("主评论数量：%d\n", system.rootCount);
                printf("总评论数量：%d\n", totalComments);
                printf("最大评论树高度：%d\n", maxDepth);
                if (system.rootCount > 0) {
                    printf("平均每主评论回复数：%.2f\n",
                           (double)(totalComments - system.rootCount) /
                           system.rootCount);
                } else {
                    printf("平均每主评论回复数：0.00\n");
                }
                printf("==============================\n\n");
                break;
            }

            case 0: { // 退出程序
                printf("感谢使用，再见！\n");
                destroyCommentSystem(&system);
                return 0;
            }

            default: {
                printf("无效的选择，请重新输入！\n");
                break;
            }
        }
    }

    destroyCommentSystem(&system);
    return 0;
}
