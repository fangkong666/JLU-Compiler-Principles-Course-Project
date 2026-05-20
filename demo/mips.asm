.data
newline_str: .asciiz "\n"
g_c_o2: .word 0
g_d_o3: .word 0
g_e_o4: .word 0
g_v1_o0: .word 0
g_v2_o1: .word 0
main_temp_4: .word 0
main_temp_5: .word 0
main_temp_6: .word 0
p1_a_o1: .word 0
p1_i_o0: .word 0
p2_a_o1: .word 0
p2_i_o0: .word 0

.text
.globl main

entry:
    j main

main:
    li $v0, 5
    syscall
    sw $v0, g_v1_o0
    li $t0, 1
    sw $t0, g_c_o2
    li $t0, 2
    sw $t0, g_d_o3
    li $t0, 3
    sw $t0, g_e_o4
    lw $t0, g_v1_o0
    li $t1, 10
    slt $t2, $t0, $t1
    sw $t2, main_temp_4
    lw $t0, main_temp_4
    beq $t0, $zero, label_3
    lw $t0, g_v1_o0
    li $t1, 10
    addu $t2, $t0, $t1
    sw $t2, main_temp_5
    lw $t0, main_temp_5
    sw $t0, g_v1_o0
    j label_4
label_3:
    lw $t0, g_v1_o0
    li $t1, 10
    subu $t2, $t0, $t1
    sw $t2, main_temp_6
    lw $t0, main_temp_6
    sw $t0, g_v1_o0
label_4:
    lw $t0, g_v1_o0
    sw $t0, p1_i_o0
    jal proc_1
    li $v0, 10
    syscall

proc_1:
    lw $t0, p1_i_o0
    sw $t0, p1_a_o1
    lw $t0, p1_a_o1
    move $a0, $t0
    li $v0, 1
    syscall
    la $a0, newline_str
    li $v0, 4
    syscall
    jr $ra

proc_2:
    lw $t0, p2_i_o0
    sw $t0, p2_a_o1
    lw $t0, p2_a_o1
    move $a0, $t0
    li $v0, 1
    syscall
    la $a0, newline_str
    li $v0, 4
    syscall
    jr $ra

