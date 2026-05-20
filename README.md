# JLU-demo1
JLU编译原理课程设计



整体流程
整个编译流程现在是：

source.txt
-> 词法分析，生成 token.txt
-> 语法分析，生成语法树并检查语法错误
-> 语义分析，建立/查询符号表并检查语义错误
-> 中间代码生成
-> 常量优化
-> MIPS 目标代码生成，输出 mips.asm
-> 放到 MARS 运行，得到程序结果

主控入口在 main.cpp (line 1)。

第 1 部分：SNL 词法分析
负责文件：

token.cpp (line 1)
source.txt (line 1)
作用说明：

token.cpp (line 99) 的 getTokenList() 是词法分析主函数。
它从 source.txt (line 1) 读取 SNL 源程序字符流。
识别出的 token 类型包括：
标识符
保留字
无符号整数
单分界符
双分界符 :=
注释
数组下标界符 ..
字符常量
识别完成后输出到 token.txt。
token.cpp (line 509) 里的 main() 只做一件事，就是调用词法分析。
对应你的要求：

输入：SNL 源程序
输出：Token 序列
第 2 部分：SNL 语法分析
负责文件：

parsePart.cpp (line 1)
parsepart.h (line 1)
var.h (line 1)
main.cpp (line 1)
作用说明：

main.cpp (line 53) 先读取 token.txt，把 token 序列载入内存。
parsePart.cpp (line 107) 的 parsell() 是语法分析主函数。
这个项目采用的是 LL(1) 预测分析，不是递归下降。
parsePart.cpp (line 203) 的 createLL1Table() 手工构造了 LL(1) 分析表。
main.cpp (line 12) 里列出了非终结符集合，基本就是 SNL 文法对应的那套符号。
语法树节点结构定义在 var.h (line 26) 的 Node。
parsePart.cpp (line 1731) 的 printTree() 负责输出语法树。
如果语法不匹配，会在 parsePart.cpp (line 44) 的 wrong() 中报错。
对应你的要求：

输入：Token 序列
输出：语法错误检查信息和语法树
第 3 部分：SNL 语义分析
负责文件：

Semantic.h (line 1)
Semantic.cpp (line 1)
var.h (line 1)
main.cpp (line 1)
作用说明：

符号表和类型系统
符号表、类型内部表示、过程参数表、记录域表等结构定义在 Semantic.h (line 10)。
当前作用域符号表栈是 var.h (line 77) 的 scope[100]。
符号表建立与管理
Semantic.cpp (line 9) createtable()：进入新作用域时建表
Semantic.cpp (line 18) destroytable()：退出作用域时销表
Semantic.cpp (line 24) searchonetable()：当前层查找
Semantic.cpp (line 39) findentry()：全局/逐层查找
Semantic.cpp (line 58) enter()：向符号表登记新标识符
声明部分建表
Semantic.cpp (line 368) typedecpart()：处理类型声明
Semantic.cpp (line 420) vardeclist()：处理变量声明
Semantic.cpp (line 527) procdecpart()：处理过程声明
Semantic.cpp (line 499) headprocess()：过程头处理
Semantic.cpp (line 452) paradeclist()：形参表处理
语句部分查表并做语义检查
Semantic.cpp (line 571) statement()：分派不同语句类型
Semantic.cpp (line 615) body()：顺序处理语句序列
Semantic.cpp (line 627) expr()：表达式类型分析
Semantic.cpp (line 770) assignstatment()：赋值语句类型匹配检查
Semantic.cpp (line 873) ifstatment()：if 条件布尔类型检查
Semantic.cpp (line 986) whilestatment()：while 条件布尔类型检查
Semantic.cpp (line 910) callstatment()：过程调用时参数个数和类型检查
Semantic.cpp (line 1015) readstatment()：读入对象必须是变量
Semantic.cpp (line 1039) writestatment()：写出表达式合法性检查
语义分析总控
Semantic.cpp (line 1054) analyze() 是语义分析总入口。
它先处理声明部分建符号表，再处理语句部分做查表与检查。
对应你的要求：

输入：语法树
输出：语义错误信息
重点：符号表建立、管理、局部作用域检查
这个项目这一点是明确做了的。
第 4 部分：目标代码生成（MIPS）
这一部分现在由“中间代码 + 优化 + MIPS 后端 + MARS 运行”共同完成。

负责文件：

mideCode.h (line 1)
midcode.cpp (line 1)
midcodePro.cpp (line 1)
opt.h (line 1)
constOptimization.cpp (line 1)
TargetCode.h (line 1)
TargetCode.cpp (line 1)
mips.asm (line 1)
main.cpp (line 1)
中间代码生成
midcodePro.cpp (line 11) GenMidCode()：中间代码总入口

midcodePro.cpp (line 40) GenProcDec()：过程入口/体中间代码

midcodePro.cpp (line 287) GenAssignS()：赋值语句四元式

midcodePro.cpp (line 164) GenExpr()：表达式四元式

midcodePro.cpp (line 81) GenIfS()：条件跳转

midcodePro.cpp (line 67) GenWhileS()：循环跳转

midcodePro.cpp (line 104) GenReadS()：读语句

midcodePro.cpp (line 96) GenWriteS()：写语句

midcodePro.cpp (line 130) GenCallS()：过程调用

midcode.cpp (line 49) GenCode()：生成单条四元式

midcode.cpp (line 145) PrintMidCode()：打印中间代码

中间代码优化
constOptimization.cpp (line 10) ConstOptimize()：常量表达式优化总入口
它会做基本块划分、常量传播、简单替换
例如把 d := c + 1 在常量已知时直接化简
MIPS 目标代码生成
这是我新增的部分：

TargetCode.h (line 1)
TargetCode.cpp (line 1)
TargetCode.cpp (line 626) GenerateMIPS() 是目标代码生成总入口。

它做的事情包括：

收集过程信息
收集变量和临时变量的存储位置
遍历优化后的四元式
映射成 MIPS 指令
输出到 mips.asm (line 1)
它当前支持的主要四元式到 MIPS 映射有：

ASSIG
ADD / SUB / MULT / DIV
EQC / LTC
JUMP / JUMP0 / LABEL
READC / WRITEC
VALACT / CALL
PENTRY / MENTRY / ENDPROC
主控接入
main.cpp (line 96) 先生成中间代码
main.cpp (line 108) 再做优化
main.cpp (line 116) 最后调用 GenerateMIPS(optCodeFile, "mips.asm")
对应你的要求：

输入：测试源程序
输出：MIPS 代码 mips.asm
在 MARS 中运行，得到程序运行结果
辅助文件
这些文件不直接属于四大功能之一，但它们支撑整个项目：

include.h (line 1)
作用：统一包含 C++ 标准库头文件

var.h (line 1)
作用：定义全局共享的数据结构和常量
包括：

语法树节点 Node
token 结构 Token
节点类型编号
全局变量声明
说明.txt (line 1)
作用：项目模块说明、编译方式说明

语法树.png (line 1)
作用：辅助展示语法树效果

最简单的功能对应表

词法分析
token.cpp (line 1)

语法分析
parsePart.cpp (line 1)
parsepart.h (line 1)

语义分析
Semantic.cpp (line 1)
Semantic.h (line 1)

中间代码生成
midcodePro.cpp (line 1)
midcode.cpp (line 1)
mideCode.h (line 1)

优化
constOptimization.cpp (line 1)
opt.h (line 1)

MIPS 目标代码生成
TargetCode.cpp (line 1)
TargetCode.h (line 1)

总控流程
main.cpp (line 1)