; Auto-generated MASM64 winmm.dll proxy thunks
OPTION CASEMAP:NONE

EXTERN g_winmm_procs:QWORD
EXTERN EnsureWinmmLoaded:PROC

.code

; Slow path: save all volatile arg registers (rcx,rdx,r8,r9,xmm0-xmm3) + r10 (index),
; call EnsureWinmmLoaded(), restore registers, and jump to resolved target.
proxy_lazy_dispatch PROC FRAME
    ; On entry: RSP is 16n+8 (normal call entry), r10 = export index
    sub rsp, 88h
    .allocstack 88h
    .endprolog
    mov [rsp+20h], rcx
    mov [rsp+28h], rdx
    mov [rsp+30h], r8
    mov [rsp+38h], r9
    mov [rsp+40h], r10
    movdqu XMMWORD PTR [rsp+48h], xmm0
    movdqu XMMWORD PTR [rsp+58h], xmm1
    movdqu XMMWORD PTR [rsp+68h], xmm2
    movdqu XMMWORD PTR [rsp+78h], xmm3
    call EnsureWinmmLoaded
    mov rcx, [rsp+20h]
    mov rdx, [rsp+28h]
    mov r8,  [rsp+30h]
    mov r9,  [rsp+38h]
    mov r10, [rsp+40h]
    movdqu xmm0, XMMWORD PTR [rsp+48h]
    movdqu xmm1, XMMWORD PTR [rsp+58h]
    movdqu xmm2, XMMWORD PTR [rsp+68h]
    movdqu xmm3, XMMWORD PTR [rsp+78h]
    add rsp, 88h
    lea rax, g_winmm_procs
    mov rax, QWORD PTR [rax + r10*8]
    test rax, rax
    jz short fail_ret
    jmp rax
fail_ret:
    xor eax, eax
    ret
proxy_lazy_dispatch ENDP

PUBLIC proxy_stub_0
proxy_stub_0 PROC
    mov rax, QWORD PTR [g_winmm_procs + 0]
    test rax, rax
    jz short lazy_0
    jmp rax
lazy_0:
    mov r10d, 0
    jmp proxy_lazy_dispatch
proxy_stub_0 ENDP
PUBLIC proxy_stub_1
proxy_stub_1 PROC
    mov rax, QWORD PTR [g_winmm_procs + 8]
    test rax, rax
    jz short lazy_1
    jmp rax
lazy_1:
    mov r10d, 1
    jmp proxy_lazy_dispatch
proxy_stub_1 ENDP
PUBLIC proxy_stub_2
proxy_stub_2 PROC
    mov rax, QWORD PTR [g_winmm_procs + 16]
    test rax, rax
    jz short lazy_2
    jmp rax
lazy_2:
    mov r10d, 2
    jmp proxy_lazy_dispatch
proxy_stub_2 ENDP
PUBLIC proxy_stub_3
proxy_stub_3 PROC
    mov rax, QWORD PTR [g_winmm_procs + 24]
    test rax, rax
    jz short lazy_3
    jmp rax
lazy_3:
    mov r10d, 3
    jmp proxy_lazy_dispatch
proxy_stub_3 ENDP
PUBLIC proxy_stub_4
proxy_stub_4 PROC
    mov rax, QWORD PTR [g_winmm_procs + 32]
    test rax, rax
    jz short lazy_4
    jmp rax
lazy_4:
    mov r10d, 4
    jmp proxy_lazy_dispatch
proxy_stub_4 ENDP
PUBLIC proxy_stub_5
proxy_stub_5 PROC
    mov rax, QWORD PTR [g_winmm_procs + 40]
    test rax, rax
    jz short lazy_5
    jmp rax
lazy_5:
    mov r10d, 5
    jmp proxy_lazy_dispatch
proxy_stub_5 ENDP
PUBLIC proxy_stub_6
proxy_stub_6 PROC
    mov rax, QWORD PTR [g_winmm_procs + 48]
    test rax, rax
    jz short lazy_6
    jmp rax
lazy_6:
    mov r10d, 6
    jmp proxy_lazy_dispatch
proxy_stub_6 ENDP
PUBLIC proxy_stub_7
proxy_stub_7 PROC
    mov rax, QWORD PTR [g_winmm_procs + 56]
    test rax, rax
    jz short lazy_7
    jmp rax
lazy_7:
    mov r10d, 7
    jmp proxy_lazy_dispatch
proxy_stub_7 ENDP
PUBLIC proxy_stub_8
proxy_stub_8 PROC
    mov rax, QWORD PTR [g_winmm_procs + 64]
    test rax, rax
    jz short lazy_8
    jmp rax
lazy_8:
    mov r10d, 8
    jmp proxy_lazy_dispatch
proxy_stub_8 ENDP
PUBLIC proxy_stub_9
proxy_stub_9 PROC
    mov rax, QWORD PTR [g_winmm_procs + 72]
    test rax, rax
    jz short lazy_9
    jmp rax
lazy_9:
    mov r10d, 9
    jmp proxy_lazy_dispatch
proxy_stub_9 ENDP
PUBLIC proxy_stub_10
proxy_stub_10 PROC
    mov rax, QWORD PTR [g_winmm_procs + 80]
    test rax, rax
    jz short lazy_10
    jmp rax
lazy_10:
    mov r10d, 10
    jmp proxy_lazy_dispatch
proxy_stub_10 ENDP
PUBLIC proxy_stub_11
proxy_stub_11 PROC
    mov rax, QWORD PTR [g_winmm_procs + 88]
    test rax, rax
    jz short lazy_11
    jmp rax
lazy_11:
    mov r10d, 11
    jmp proxy_lazy_dispatch
proxy_stub_11 ENDP
PUBLIC proxy_stub_12
proxy_stub_12 PROC
    mov rax, QWORD PTR [g_winmm_procs + 96]
    test rax, rax
    jz short lazy_12
    jmp rax
lazy_12:
    mov r10d, 12
    jmp proxy_lazy_dispatch
proxy_stub_12 ENDP
PUBLIC proxy_stub_13
proxy_stub_13 PROC
    mov rax, QWORD PTR [g_winmm_procs + 104]
    test rax, rax
    jz short lazy_13
    jmp rax
lazy_13:
    mov r10d, 13
    jmp proxy_lazy_dispatch
proxy_stub_13 ENDP
PUBLIC proxy_stub_14
proxy_stub_14 PROC
    mov rax, QWORD PTR [g_winmm_procs + 112]
    test rax, rax
    jz short lazy_14
    jmp rax
lazy_14:
    mov r10d, 14
    jmp proxy_lazy_dispatch
proxy_stub_14 ENDP
PUBLIC proxy_stub_15
proxy_stub_15 PROC
    mov rax, QWORD PTR [g_winmm_procs + 120]
    test rax, rax
    jz short lazy_15
    jmp rax
lazy_15:
    mov r10d, 15
    jmp proxy_lazy_dispatch
proxy_stub_15 ENDP
PUBLIC proxy_stub_16
proxy_stub_16 PROC
    mov rax, QWORD PTR [g_winmm_procs + 128]
    test rax, rax
    jz short lazy_16
    jmp rax
lazy_16:
    mov r10d, 16
    jmp proxy_lazy_dispatch
proxy_stub_16 ENDP
PUBLIC proxy_stub_17
proxy_stub_17 PROC
    mov rax, QWORD PTR [g_winmm_procs + 136]
    test rax, rax
    jz short lazy_17
    jmp rax
lazy_17:
    mov r10d, 17
    jmp proxy_lazy_dispatch
proxy_stub_17 ENDP
PUBLIC proxy_stub_18
proxy_stub_18 PROC
    mov rax, QWORD PTR [g_winmm_procs + 144]
    test rax, rax
    jz short lazy_18
    jmp rax
lazy_18:
    mov r10d, 18
    jmp proxy_lazy_dispatch
proxy_stub_18 ENDP
PUBLIC proxy_stub_19
proxy_stub_19 PROC
    mov rax, QWORD PTR [g_winmm_procs + 152]
    test rax, rax
    jz short lazy_19
    jmp rax
lazy_19:
    mov r10d, 19
    jmp proxy_lazy_dispatch
proxy_stub_19 ENDP
PUBLIC proxy_stub_20
proxy_stub_20 PROC
    mov rax, QWORD PTR [g_winmm_procs + 160]
    test rax, rax
    jz short lazy_20
    jmp rax
lazy_20:
    mov r10d, 20
    jmp proxy_lazy_dispatch
proxy_stub_20 ENDP
PUBLIC proxy_stub_21
proxy_stub_21 PROC
    mov rax, QWORD PTR [g_winmm_procs + 168]
    test rax, rax
    jz short lazy_21
    jmp rax
lazy_21:
    mov r10d, 21
    jmp proxy_lazy_dispatch
proxy_stub_21 ENDP
PUBLIC proxy_stub_22
proxy_stub_22 PROC
    mov rax, QWORD PTR [g_winmm_procs + 176]
    test rax, rax
    jz short lazy_22
    jmp rax
lazy_22:
    mov r10d, 22
    jmp proxy_lazy_dispatch
proxy_stub_22 ENDP
PUBLIC proxy_stub_23
proxy_stub_23 PROC
    mov rax, QWORD PTR [g_winmm_procs + 184]
    test rax, rax
    jz short lazy_23
    jmp rax
lazy_23:
    mov r10d, 23
    jmp proxy_lazy_dispatch
proxy_stub_23 ENDP
PUBLIC proxy_stub_24
proxy_stub_24 PROC
    mov rax, QWORD PTR [g_winmm_procs + 192]
    test rax, rax
    jz short lazy_24
    jmp rax
lazy_24:
    mov r10d, 24
    jmp proxy_lazy_dispatch
proxy_stub_24 ENDP
PUBLIC proxy_stub_25
proxy_stub_25 PROC
    mov rax, QWORD PTR [g_winmm_procs + 200]
    test rax, rax
    jz short lazy_25
    jmp rax
lazy_25:
    mov r10d, 25
    jmp proxy_lazy_dispatch
proxy_stub_25 ENDP
PUBLIC proxy_stub_26
proxy_stub_26 PROC
    mov rax, QWORD PTR [g_winmm_procs + 208]
    test rax, rax
    jz short lazy_26
    jmp rax
lazy_26:
    mov r10d, 26
    jmp proxy_lazy_dispatch
proxy_stub_26 ENDP
PUBLIC proxy_stub_27
proxy_stub_27 PROC
    mov rax, QWORD PTR [g_winmm_procs + 216]
    test rax, rax
    jz short lazy_27
    jmp rax
lazy_27:
    mov r10d, 27
    jmp proxy_lazy_dispatch
proxy_stub_27 ENDP
PUBLIC proxy_stub_28
proxy_stub_28 PROC
    mov rax, QWORD PTR [g_winmm_procs + 224]
    test rax, rax
    jz short lazy_28
    jmp rax
lazy_28:
    mov r10d, 28
    jmp proxy_lazy_dispatch
proxy_stub_28 ENDP
PUBLIC proxy_stub_29
proxy_stub_29 PROC
    mov rax, QWORD PTR [g_winmm_procs + 232]
    test rax, rax
    jz short lazy_29
    jmp rax
lazy_29:
    mov r10d, 29
    jmp proxy_lazy_dispatch
proxy_stub_29 ENDP
PUBLIC proxy_stub_30
proxy_stub_30 PROC
    mov rax, QWORD PTR [g_winmm_procs + 240]
    test rax, rax
    jz short lazy_30
    jmp rax
lazy_30:
    mov r10d, 30
    jmp proxy_lazy_dispatch
proxy_stub_30 ENDP
PUBLIC proxy_stub_31
proxy_stub_31 PROC
    mov rax, QWORD PTR [g_winmm_procs + 248]
    test rax, rax
    jz short lazy_31
    jmp rax
lazy_31:
    mov r10d, 31
    jmp proxy_lazy_dispatch
proxy_stub_31 ENDP
PUBLIC proxy_stub_32
proxy_stub_32 PROC
    mov rax, QWORD PTR [g_winmm_procs + 256]
    test rax, rax
    jz short lazy_32
    jmp rax
lazy_32:
    mov r10d, 32
    jmp proxy_lazy_dispatch
proxy_stub_32 ENDP
PUBLIC proxy_stub_33
proxy_stub_33 PROC
    mov rax, QWORD PTR [g_winmm_procs + 264]
    test rax, rax
    jz short lazy_33
    jmp rax
lazy_33:
    mov r10d, 33
    jmp proxy_lazy_dispatch
proxy_stub_33 ENDP
PUBLIC proxy_stub_34
proxy_stub_34 PROC
    mov rax, QWORD PTR [g_winmm_procs + 272]
    test rax, rax
    jz short lazy_34
    jmp rax
lazy_34:
    mov r10d, 34
    jmp proxy_lazy_dispatch
proxy_stub_34 ENDP
PUBLIC proxy_stub_35
proxy_stub_35 PROC
    mov rax, QWORD PTR [g_winmm_procs + 280]
    test rax, rax
    jz short lazy_35
    jmp rax
lazy_35:
    mov r10d, 35
    jmp proxy_lazy_dispatch
proxy_stub_35 ENDP
PUBLIC proxy_stub_36
proxy_stub_36 PROC
    mov rax, QWORD PTR [g_winmm_procs + 288]
    test rax, rax
    jz short lazy_36
    jmp rax
lazy_36:
    mov r10d, 36
    jmp proxy_lazy_dispatch
proxy_stub_36 ENDP
PUBLIC proxy_stub_37
proxy_stub_37 PROC
    mov rax, QWORD PTR [g_winmm_procs + 296]
    test rax, rax
    jz short lazy_37
    jmp rax
lazy_37:
    mov r10d, 37
    jmp proxy_lazy_dispatch
proxy_stub_37 ENDP
PUBLIC proxy_stub_38
proxy_stub_38 PROC
    mov rax, QWORD PTR [g_winmm_procs + 304]
    test rax, rax
    jz short lazy_38
    jmp rax
lazy_38:
    mov r10d, 38
    jmp proxy_lazy_dispatch
proxy_stub_38 ENDP
PUBLIC proxy_stub_39
proxy_stub_39 PROC
    mov rax, QWORD PTR [g_winmm_procs + 312]
    test rax, rax
    jz short lazy_39
    jmp rax
lazy_39:
    mov r10d, 39
    jmp proxy_lazy_dispatch
proxy_stub_39 ENDP
PUBLIC proxy_stub_40
proxy_stub_40 PROC
    mov rax, QWORD PTR [g_winmm_procs + 320]
    test rax, rax
    jz short lazy_40
    jmp rax
lazy_40:
    mov r10d, 40
    jmp proxy_lazy_dispatch
proxy_stub_40 ENDP
PUBLIC proxy_stub_41
proxy_stub_41 PROC
    mov rax, QWORD PTR [g_winmm_procs + 328]
    test rax, rax
    jz short lazy_41
    jmp rax
lazy_41:
    mov r10d, 41
    jmp proxy_lazy_dispatch
proxy_stub_41 ENDP
PUBLIC proxy_stub_42
proxy_stub_42 PROC
    mov rax, QWORD PTR [g_winmm_procs + 336]
    test rax, rax
    jz short lazy_42
    jmp rax
lazy_42:
    mov r10d, 42
    jmp proxy_lazy_dispatch
proxy_stub_42 ENDP
PUBLIC proxy_stub_43
proxy_stub_43 PROC
    mov rax, QWORD PTR [g_winmm_procs + 344]
    test rax, rax
    jz short lazy_43
    jmp rax
lazy_43:
    mov r10d, 43
    jmp proxy_lazy_dispatch
proxy_stub_43 ENDP
PUBLIC proxy_stub_44
proxy_stub_44 PROC
    mov rax, QWORD PTR [g_winmm_procs + 352]
    test rax, rax
    jz short lazy_44
    jmp rax
lazy_44:
    mov r10d, 44
    jmp proxy_lazy_dispatch
proxy_stub_44 ENDP
PUBLIC proxy_stub_45
proxy_stub_45 PROC
    mov rax, QWORD PTR [g_winmm_procs + 360]
    test rax, rax
    jz short lazy_45
    jmp rax
lazy_45:
    mov r10d, 45
    jmp proxy_lazy_dispatch
proxy_stub_45 ENDP
PUBLIC proxy_stub_46
proxy_stub_46 PROC
    mov rax, QWORD PTR [g_winmm_procs + 368]
    test rax, rax
    jz short lazy_46
    jmp rax
lazy_46:
    mov r10d, 46
    jmp proxy_lazy_dispatch
proxy_stub_46 ENDP
PUBLIC proxy_stub_47
proxy_stub_47 PROC
    mov rax, QWORD PTR [g_winmm_procs + 376]
    test rax, rax
    jz short lazy_47
    jmp rax
lazy_47:
    mov r10d, 47
    jmp proxy_lazy_dispatch
proxy_stub_47 ENDP
PUBLIC proxy_stub_48
proxy_stub_48 PROC
    mov rax, QWORD PTR [g_winmm_procs + 384]
    test rax, rax
    jz short lazy_48
    jmp rax
lazy_48:
    mov r10d, 48
    jmp proxy_lazy_dispatch
proxy_stub_48 ENDP
PUBLIC proxy_stub_49
proxy_stub_49 PROC
    mov rax, QWORD PTR [g_winmm_procs + 392]
    test rax, rax
    jz short lazy_49
    jmp rax
lazy_49:
    mov r10d, 49
    jmp proxy_lazy_dispatch
proxy_stub_49 ENDP
PUBLIC proxy_stub_50
proxy_stub_50 PROC
    mov rax, QWORD PTR [g_winmm_procs + 400]
    test rax, rax
    jz short lazy_50
    jmp rax
lazy_50:
    mov r10d, 50
    jmp proxy_lazy_dispatch
proxy_stub_50 ENDP
PUBLIC proxy_stub_51
proxy_stub_51 PROC
    mov rax, QWORD PTR [g_winmm_procs + 408]
    test rax, rax
    jz short lazy_51
    jmp rax
lazy_51:
    mov r10d, 51
    jmp proxy_lazy_dispatch
proxy_stub_51 ENDP
PUBLIC proxy_stub_52
proxy_stub_52 PROC
    mov rax, QWORD PTR [g_winmm_procs + 416]
    test rax, rax
    jz short lazy_52
    jmp rax
lazy_52:
    mov r10d, 52
    jmp proxy_lazy_dispatch
proxy_stub_52 ENDP
PUBLIC proxy_stub_53
proxy_stub_53 PROC
    mov rax, QWORD PTR [g_winmm_procs + 424]
    test rax, rax
    jz short lazy_53
    jmp rax
lazy_53:
    mov r10d, 53
    jmp proxy_lazy_dispatch
proxy_stub_53 ENDP
PUBLIC proxy_stub_54
proxy_stub_54 PROC
    mov rax, QWORD PTR [g_winmm_procs + 432]
    test rax, rax
    jz short lazy_54
    jmp rax
lazy_54:
    mov r10d, 54
    jmp proxy_lazy_dispatch
proxy_stub_54 ENDP
PUBLIC proxy_stub_55
proxy_stub_55 PROC
    mov rax, QWORD PTR [g_winmm_procs + 440]
    test rax, rax
    jz short lazy_55
    jmp rax
lazy_55:
    mov r10d, 55
    jmp proxy_lazy_dispatch
proxy_stub_55 ENDP
PUBLIC proxy_stub_56
proxy_stub_56 PROC
    mov rax, QWORD PTR [g_winmm_procs + 448]
    test rax, rax
    jz short lazy_56
    jmp rax
lazy_56:
    mov r10d, 56
    jmp proxy_lazy_dispatch
proxy_stub_56 ENDP
PUBLIC proxy_stub_57
proxy_stub_57 PROC
    mov rax, QWORD PTR [g_winmm_procs + 456]
    test rax, rax
    jz short lazy_57
    jmp rax
lazy_57:
    mov r10d, 57
    jmp proxy_lazy_dispatch
proxy_stub_57 ENDP
PUBLIC proxy_stub_58
proxy_stub_58 PROC
    mov rax, QWORD PTR [g_winmm_procs + 464]
    test rax, rax
    jz short lazy_58
    jmp rax
lazy_58:
    mov r10d, 58
    jmp proxy_lazy_dispatch
proxy_stub_58 ENDP
PUBLIC proxy_stub_59
proxy_stub_59 PROC
    mov rax, QWORD PTR [g_winmm_procs + 472]
    test rax, rax
    jz short lazy_59
    jmp rax
lazy_59:
    mov r10d, 59
    jmp proxy_lazy_dispatch
proxy_stub_59 ENDP
PUBLIC proxy_stub_60
proxy_stub_60 PROC
    mov rax, QWORD PTR [g_winmm_procs + 480]
    test rax, rax
    jz short lazy_60
    jmp rax
lazy_60:
    mov r10d, 60
    jmp proxy_lazy_dispatch
proxy_stub_60 ENDP
PUBLIC proxy_stub_61
proxy_stub_61 PROC
    mov rax, QWORD PTR [g_winmm_procs + 488]
    test rax, rax
    jz short lazy_61
    jmp rax
lazy_61:
    mov r10d, 61
    jmp proxy_lazy_dispatch
proxy_stub_61 ENDP
PUBLIC proxy_stub_62
proxy_stub_62 PROC
    mov rax, QWORD PTR [g_winmm_procs + 496]
    test rax, rax
    jz short lazy_62
    jmp rax
lazy_62:
    mov r10d, 62
    jmp proxy_lazy_dispatch
proxy_stub_62 ENDP
PUBLIC proxy_stub_63
proxy_stub_63 PROC
    mov rax, QWORD PTR [g_winmm_procs + 504]
    test rax, rax
    jz short lazy_63
    jmp rax
lazy_63:
    mov r10d, 63
    jmp proxy_lazy_dispatch
proxy_stub_63 ENDP
PUBLIC proxy_stub_64
proxy_stub_64 PROC
    mov rax, QWORD PTR [g_winmm_procs + 512]
    test rax, rax
    jz short lazy_64
    jmp rax
lazy_64:
    mov r10d, 64
    jmp proxy_lazy_dispatch
proxy_stub_64 ENDP
PUBLIC proxy_stub_65
proxy_stub_65 PROC
    mov rax, QWORD PTR [g_winmm_procs + 520]
    test rax, rax
    jz short lazy_65
    jmp rax
lazy_65:
    mov r10d, 65
    jmp proxy_lazy_dispatch
proxy_stub_65 ENDP
PUBLIC proxy_stub_66
proxy_stub_66 PROC
    mov rax, QWORD PTR [g_winmm_procs + 528]
    test rax, rax
    jz short lazy_66
    jmp rax
lazy_66:
    mov r10d, 66
    jmp proxy_lazy_dispatch
proxy_stub_66 ENDP
PUBLIC proxy_stub_67
proxy_stub_67 PROC
    mov rax, QWORD PTR [g_winmm_procs + 536]
    test rax, rax
    jz short lazy_67
    jmp rax
lazy_67:
    mov r10d, 67
    jmp proxy_lazy_dispatch
proxy_stub_67 ENDP
PUBLIC proxy_stub_68
proxy_stub_68 PROC
    mov rax, QWORD PTR [g_winmm_procs + 544]
    test rax, rax
    jz short lazy_68
    jmp rax
lazy_68:
    mov r10d, 68
    jmp proxy_lazy_dispatch
proxy_stub_68 ENDP
PUBLIC proxy_stub_69
proxy_stub_69 PROC
    mov rax, QWORD PTR [g_winmm_procs + 552]
    test rax, rax
    jz short lazy_69
    jmp rax
lazy_69:
    mov r10d, 69
    jmp proxy_lazy_dispatch
proxy_stub_69 ENDP
PUBLIC proxy_stub_70
proxy_stub_70 PROC
    mov rax, QWORD PTR [g_winmm_procs + 560]
    test rax, rax
    jz short lazy_70
    jmp rax
lazy_70:
    mov r10d, 70
    jmp proxy_lazy_dispatch
proxy_stub_70 ENDP
PUBLIC proxy_stub_71
proxy_stub_71 PROC
    mov rax, QWORD PTR [g_winmm_procs + 568]
    test rax, rax
    jz short lazy_71
    jmp rax
lazy_71:
    mov r10d, 71
    jmp proxy_lazy_dispatch
proxy_stub_71 ENDP
PUBLIC proxy_stub_72
proxy_stub_72 PROC
    mov rax, QWORD PTR [g_winmm_procs + 576]
    test rax, rax
    jz short lazy_72
    jmp rax
lazy_72:
    mov r10d, 72
    jmp proxy_lazy_dispatch
proxy_stub_72 ENDP
PUBLIC proxy_stub_73
proxy_stub_73 PROC
    mov rax, QWORD PTR [g_winmm_procs + 584]
    test rax, rax
    jz short lazy_73
    jmp rax
lazy_73:
    mov r10d, 73
    jmp proxy_lazy_dispatch
proxy_stub_73 ENDP
PUBLIC proxy_stub_74
proxy_stub_74 PROC
    mov rax, QWORD PTR [g_winmm_procs + 592]
    test rax, rax
    jz short lazy_74
    jmp rax
lazy_74:
    mov r10d, 74
    jmp proxy_lazy_dispatch
proxy_stub_74 ENDP
PUBLIC proxy_stub_75
proxy_stub_75 PROC
    mov rax, QWORD PTR [g_winmm_procs + 600]
    test rax, rax
    jz short lazy_75
    jmp rax
lazy_75:
    mov r10d, 75
    jmp proxy_lazy_dispatch
proxy_stub_75 ENDP
PUBLIC proxy_stub_76
proxy_stub_76 PROC
    mov rax, QWORD PTR [g_winmm_procs + 608]
    test rax, rax
    jz short lazy_76
    jmp rax
lazy_76:
    mov r10d, 76
    jmp proxy_lazy_dispatch
proxy_stub_76 ENDP
PUBLIC proxy_stub_77
proxy_stub_77 PROC
    mov rax, QWORD PTR [g_winmm_procs + 616]
    test rax, rax
    jz short lazy_77
    jmp rax
lazy_77:
    mov r10d, 77
    jmp proxy_lazy_dispatch
proxy_stub_77 ENDP
PUBLIC proxy_stub_78
proxy_stub_78 PROC
    mov rax, QWORD PTR [g_winmm_procs + 624]
    test rax, rax
    jz short lazy_78
    jmp rax
lazy_78:
    mov r10d, 78
    jmp proxy_lazy_dispatch
proxy_stub_78 ENDP
PUBLIC proxy_stub_79
proxy_stub_79 PROC
    mov rax, QWORD PTR [g_winmm_procs + 632]
    test rax, rax
    jz short lazy_79
    jmp rax
lazy_79:
    mov r10d, 79
    jmp proxy_lazy_dispatch
proxy_stub_79 ENDP
PUBLIC proxy_stub_80
proxy_stub_80 PROC
    mov rax, QWORD PTR [g_winmm_procs + 640]
    test rax, rax
    jz short lazy_80
    jmp rax
lazy_80:
    mov r10d, 80
    jmp proxy_lazy_dispatch
proxy_stub_80 ENDP
PUBLIC proxy_stub_81
proxy_stub_81 PROC
    mov rax, QWORD PTR [g_winmm_procs + 648]
    test rax, rax
    jz short lazy_81
    jmp rax
lazy_81:
    mov r10d, 81
    jmp proxy_lazy_dispatch
proxy_stub_81 ENDP
PUBLIC proxy_stub_82
proxy_stub_82 PROC
    mov rax, QWORD PTR [g_winmm_procs + 656]
    test rax, rax
    jz short lazy_82
    jmp rax
lazy_82:
    mov r10d, 82
    jmp proxy_lazy_dispatch
proxy_stub_82 ENDP
PUBLIC proxy_stub_83
proxy_stub_83 PROC
    mov rax, QWORD PTR [g_winmm_procs + 664]
    test rax, rax
    jz short lazy_83
    jmp rax
lazy_83:
    mov r10d, 83
    jmp proxy_lazy_dispatch
proxy_stub_83 ENDP
PUBLIC proxy_stub_84
proxy_stub_84 PROC
    mov rax, QWORD PTR [g_winmm_procs + 672]
    test rax, rax
    jz short lazy_84
    jmp rax
lazy_84:
    mov r10d, 84
    jmp proxy_lazy_dispatch
proxy_stub_84 ENDP
PUBLIC proxy_stub_85
proxy_stub_85 PROC
    mov rax, QWORD PTR [g_winmm_procs + 680]
    test rax, rax
    jz short lazy_85
    jmp rax
lazy_85:
    mov r10d, 85
    jmp proxy_lazy_dispatch
proxy_stub_85 ENDP
PUBLIC proxy_stub_86
proxy_stub_86 PROC
    mov rax, QWORD PTR [g_winmm_procs + 688]
    test rax, rax
    jz short lazy_86
    jmp rax
lazy_86:
    mov r10d, 86
    jmp proxy_lazy_dispatch
proxy_stub_86 ENDP
PUBLIC proxy_stub_87
proxy_stub_87 PROC
    mov rax, QWORD PTR [g_winmm_procs + 696]
    test rax, rax
    jz short lazy_87
    jmp rax
lazy_87:
    mov r10d, 87
    jmp proxy_lazy_dispatch
proxy_stub_87 ENDP
PUBLIC proxy_stub_88
proxy_stub_88 PROC
    mov rax, QWORD PTR [g_winmm_procs + 704]
    test rax, rax
    jz short lazy_88
    jmp rax
lazy_88:
    mov r10d, 88
    jmp proxy_lazy_dispatch
proxy_stub_88 ENDP
PUBLIC proxy_stub_89
proxy_stub_89 PROC
    mov rax, QWORD PTR [g_winmm_procs + 712]
    test rax, rax
    jz short lazy_89
    jmp rax
lazy_89:
    mov r10d, 89
    jmp proxy_lazy_dispatch
proxy_stub_89 ENDP
PUBLIC proxy_stub_90
proxy_stub_90 PROC
    mov rax, QWORD PTR [g_winmm_procs + 720]
    test rax, rax
    jz short lazy_90
    jmp rax
lazy_90:
    mov r10d, 90
    jmp proxy_lazy_dispatch
proxy_stub_90 ENDP
PUBLIC proxy_stub_91
proxy_stub_91 PROC
    mov rax, QWORD PTR [g_winmm_procs + 728]
    test rax, rax
    jz short lazy_91
    jmp rax
lazy_91:
    mov r10d, 91
    jmp proxy_lazy_dispatch
proxy_stub_91 ENDP
PUBLIC proxy_stub_92
proxy_stub_92 PROC
    mov rax, QWORD PTR [g_winmm_procs + 736]
    test rax, rax
    jz short lazy_92
    jmp rax
lazy_92:
    mov r10d, 92
    jmp proxy_lazy_dispatch
proxy_stub_92 ENDP
PUBLIC proxy_stub_93
proxy_stub_93 PROC
    mov rax, QWORD PTR [g_winmm_procs + 744]
    test rax, rax
    jz short lazy_93
    jmp rax
lazy_93:
    mov r10d, 93
    jmp proxy_lazy_dispatch
proxy_stub_93 ENDP
PUBLIC proxy_stub_94
proxy_stub_94 PROC
    mov rax, QWORD PTR [g_winmm_procs + 752]
    test rax, rax
    jz short lazy_94
    jmp rax
lazy_94:
    mov r10d, 94
    jmp proxy_lazy_dispatch
proxy_stub_94 ENDP
PUBLIC proxy_stub_95
proxy_stub_95 PROC
    mov rax, QWORD PTR [g_winmm_procs + 760]
    test rax, rax
    jz short lazy_95
    jmp rax
lazy_95:
    mov r10d, 95
    jmp proxy_lazy_dispatch
proxy_stub_95 ENDP
PUBLIC proxy_stub_96
proxy_stub_96 PROC
    mov rax, QWORD PTR [g_winmm_procs + 768]
    test rax, rax
    jz short lazy_96
    jmp rax
lazy_96:
    mov r10d, 96
    jmp proxy_lazy_dispatch
proxy_stub_96 ENDP
PUBLIC proxy_stub_97
proxy_stub_97 PROC
    mov rax, QWORD PTR [g_winmm_procs + 776]
    test rax, rax
    jz short lazy_97
    jmp rax
lazy_97:
    mov r10d, 97
    jmp proxy_lazy_dispatch
proxy_stub_97 ENDP
PUBLIC proxy_stub_98
proxy_stub_98 PROC
    mov rax, QWORD PTR [g_winmm_procs + 784]
    test rax, rax
    jz short lazy_98
    jmp rax
lazy_98:
    mov r10d, 98
    jmp proxy_lazy_dispatch
proxy_stub_98 ENDP
PUBLIC proxy_stub_99
proxy_stub_99 PROC
    mov rax, QWORD PTR [g_winmm_procs + 792]
    test rax, rax
    jz short lazy_99
    jmp rax
lazy_99:
    mov r10d, 99
    jmp proxy_lazy_dispatch
proxy_stub_99 ENDP
PUBLIC proxy_stub_100
proxy_stub_100 PROC
    mov rax, QWORD PTR [g_winmm_procs + 800]
    test rax, rax
    jz short lazy_100
    jmp rax
lazy_100:
    mov r10d, 100
    jmp proxy_lazy_dispatch
proxy_stub_100 ENDP
PUBLIC proxy_stub_101
proxy_stub_101 PROC
    mov rax, QWORD PTR [g_winmm_procs + 808]
    test rax, rax
    jz short lazy_101
    jmp rax
lazy_101:
    mov r10d, 101
    jmp proxy_lazy_dispatch
proxy_stub_101 ENDP
PUBLIC proxy_stub_102
proxy_stub_102 PROC
    mov rax, QWORD PTR [g_winmm_procs + 816]
    test rax, rax
    jz short lazy_102
    jmp rax
lazy_102:
    mov r10d, 102
    jmp proxy_lazy_dispatch
proxy_stub_102 ENDP
PUBLIC proxy_stub_103
proxy_stub_103 PROC
    mov rax, QWORD PTR [g_winmm_procs + 824]
    test rax, rax
    jz short lazy_103
    jmp rax
lazy_103:
    mov r10d, 103
    jmp proxy_lazy_dispatch
proxy_stub_103 ENDP
PUBLIC proxy_stub_104
proxy_stub_104 PROC
    mov rax, QWORD PTR [g_winmm_procs + 832]
    test rax, rax
    jz short lazy_104
    jmp rax
lazy_104:
    mov r10d, 104
    jmp proxy_lazy_dispatch
proxy_stub_104 ENDP
PUBLIC proxy_stub_105
proxy_stub_105 PROC
    mov rax, QWORD PTR [g_winmm_procs + 840]
    test rax, rax
    jz short lazy_105
    jmp rax
lazy_105:
    mov r10d, 105
    jmp proxy_lazy_dispatch
proxy_stub_105 ENDP
PUBLIC proxy_stub_106
proxy_stub_106 PROC
    mov rax, QWORD PTR [g_winmm_procs + 848]
    test rax, rax
    jz short lazy_106
    jmp rax
lazy_106:
    mov r10d, 106
    jmp proxy_lazy_dispatch
proxy_stub_106 ENDP
PUBLIC proxy_stub_107
proxy_stub_107 PROC
    mov rax, QWORD PTR [g_winmm_procs + 856]
    test rax, rax
    jz short lazy_107
    jmp rax
lazy_107:
    mov r10d, 107
    jmp proxy_lazy_dispatch
proxy_stub_107 ENDP
PUBLIC proxy_stub_108
proxy_stub_108 PROC
    mov rax, QWORD PTR [g_winmm_procs + 864]
    test rax, rax
    jz short lazy_108
    jmp rax
lazy_108:
    mov r10d, 108
    jmp proxy_lazy_dispatch
proxy_stub_108 ENDP
PUBLIC proxy_stub_109
proxy_stub_109 PROC
    mov rax, QWORD PTR [g_winmm_procs + 872]
    test rax, rax
    jz short lazy_109
    jmp rax
lazy_109:
    mov r10d, 109
    jmp proxy_lazy_dispatch
proxy_stub_109 ENDP
PUBLIC proxy_stub_110
proxy_stub_110 PROC
    mov rax, QWORD PTR [g_winmm_procs + 880]
    test rax, rax
    jz short lazy_110
    jmp rax
lazy_110:
    mov r10d, 110
    jmp proxy_lazy_dispatch
proxy_stub_110 ENDP
PUBLIC proxy_stub_111
proxy_stub_111 PROC
    mov rax, QWORD PTR [g_winmm_procs + 888]
    test rax, rax
    jz short lazy_111
    jmp rax
lazy_111:
    mov r10d, 111
    jmp proxy_lazy_dispatch
proxy_stub_111 ENDP
PUBLIC proxy_stub_112
proxy_stub_112 PROC
    mov rax, QWORD PTR [g_winmm_procs + 896]
    test rax, rax
    jz short lazy_112
    jmp rax
lazy_112:
    mov r10d, 112
    jmp proxy_lazy_dispatch
proxy_stub_112 ENDP
PUBLIC proxy_stub_113
proxy_stub_113 PROC
    mov rax, QWORD PTR [g_winmm_procs + 904]
    test rax, rax
    jz short lazy_113
    jmp rax
lazy_113:
    mov r10d, 113
    jmp proxy_lazy_dispatch
proxy_stub_113 ENDP
PUBLIC proxy_stub_114
proxy_stub_114 PROC
    mov rax, QWORD PTR [g_winmm_procs + 912]
    test rax, rax
    jz short lazy_114
    jmp rax
lazy_114:
    mov r10d, 114
    jmp proxy_lazy_dispatch
proxy_stub_114 ENDP
PUBLIC proxy_stub_115
proxy_stub_115 PROC
    mov rax, QWORD PTR [g_winmm_procs + 920]
    test rax, rax
    jz short lazy_115
    jmp rax
lazy_115:
    mov r10d, 115
    jmp proxy_lazy_dispatch
proxy_stub_115 ENDP
PUBLIC proxy_stub_116
proxy_stub_116 PROC
    mov rax, QWORD PTR [g_winmm_procs + 928]
    test rax, rax
    jz short lazy_116
    jmp rax
lazy_116:
    mov r10d, 116
    jmp proxy_lazy_dispatch
proxy_stub_116 ENDP
PUBLIC proxy_stub_117
proxy_stub_117 PROC
    mov rax, QWORD PTR [g_winmm_procs + 936]
    test rax, rax
    jz short lazy_117
    jmp rax
lazy_117:
    mov r10d, 117
    jmp proxy_lazy_dispatch
proxy_stub_117 ENDP
PUBLIC proxy_stub_118
proxy_stub_118 PROC
    mov rax, QWORD PTR [g_winmm_procs + 944]
    test rax, rax
    jz short lazy_118
    jmp rax
lazy_118:
    mov r10d, 118
    jmp proxy_lazy_dispatch
proxy_stub_118 ENDP
PUBLIC proxy_stub_119
proxy_stub_119 PROC
    mov rax, QWORD PTR [g_winmm_procs + 952]
    test rax, rax
    jz short lazy_119
    jmp rax
lazy_119:
    mov r10d, 119
    jmp proxy_lazy_dispatch
proxy_stub_119 ENDP
PUBLIC proxy_stub_120
proxy_stub_120 PROC
    mov rax, QWORD PTR [g_winmm_procs + 960]
    test rax, rax
    jz short lazy_120
    jmp rax
lazy_120:
    mov r10d, 120
    jmp proxy_lazy_dispatch
proxy_stub_120 ENDP
PUBLIC proxy_stub_121
proxy_stub_121 PROC
    mov rax, QWORD PTR [g_winmm_procs + 968]
    test rax, rax
    jz short lazy_121
    jmp rax
lazy_121:
    mov r10d, 121
    jmp proxy_lazy_dispatch
proxy_stub_121 ENDP
PUBLIC proxy_stub_122
proxy_stub_122 PROC
    mov rax, QWORD PTR [g_winmm_procs + 976]
    test rax, rax
    jz short lazy_122
    jmp rax
lazy_122:
    mov r10d, 122
    jmp proxy_lazy_dispatch
proxy_stub_122 ENDP
PUBLIC proxy_stub_123
proxy_stub_123 PROC
    mov rax, QWORD PTR [g_winmm_procs + 984]
    test rax, rax
    jz short lazy_123
    jmp rax
lazy_123:
    mov r10d, 123
    jmp proxy_lazy_dispatch
proxy_stub_123 ENDP
PUBLIC proxy_stub_124
proxy_stub_124 PROC
    mov rax, QWORD PTR [g_winmm_procs + 992]
    test rax, rax
    jz short lazy_124
    jmp rax
lazy_124:
    mov r10d, 124
    jmp proxy_lazy_dispatch
proxy_stub_124 ENDP
PUBLIC proxy_stub_125
proxy_stub_125 PROC
    mov rax, QWORD PTR [g_winmm_procs + 1000]
    test rax, rax
    jz short lazy_125
    jmp rax
lazy_125:
    mov r10d, 125
    jmp proxy_lazy_dispatch
proxy_stub_125 ENDP
PUBLIC proxy_stub_126
proxy_stub_126 PROC
    mov rax, QWORD PTR [g_winmm_procs + 1008]
    test rax, rax
    jz short lazy_126
    jmp rax
lazy_126:
    mov r10d, 126
    jmp proxy_lazy_dispatch
proxy_stub_126 ENDP
PUBLIC proxy_stub_127
proxy_stub_127 PROC
    mov rax, QWORD PTR [g_winmm_procs + 1016]
    test rax, rax
    jz short lazy_127
    jmp rax
lazy_127:
    mov r10d, 127
    jmp proxy_lazy_dispatch
proxy_stub_127 ENDP
PUBLIC proxy_stub_128
proxy_stub_128 PROC
    mov rax, QWORD PTR [g_winmm_procs + 1024]
    test rax, rax
    jz short lazy_128
    jmp rax
lazy_128:
    mov r10d, 128
    jmp proxy_lazy_dispatch
proxy_stub_128 ENDP
PUBLIC proxy_stub_129
proxy_stub_129 PROC
    mov rax, QWORD PTR [g_winmm_procs + 1032]
    test rax, rax
    jz short lazy_129
    jmp rax
lazy_129:
    mov r10d, 129
    jmp proxy_lazy_dispatch
proxy_stub_129 ENDP
PUBLIC proxy_stub_130
proxy_stub_130 PROC
    mov rax, QWORD PTR [g_winmm_procs + 1040]
    test rax, rax
    jz short lazy_130
    jmp rax
lazy_130:
    mov r10d, 130
    jmp proxy_lazy_dispatch
proxy_stub_130 ENDP
PUBLIC proxy_stub_131
proxy_stub_131 PROC
    mov rax, QWORD PTR [g_winmm_procs + 1048]
    test rax, rax
    jz short lazy_131
    jmp rax
lazy_131:
    mov r10d, 131
    jmp proxy_lazy_dispatch
proxy_stub_131 ENDP
PUBLIC proxy_stub_132
proxy_stub_132 PROC
    mov rax, QWORD PTR [g_winmm_procs + 1056]
    test rax, rax
    jz short lazy_132
    jmp rax
lazy_132:
    mov r10d, 132
    jmp proxy_lazy_dispatch
proxy_stub_132 ENDP
PUBLIC proxy_stub_133
proxy_stub_133 PROC
    mov rax, QWORD PTR [g_winmm_procs + 1064]
    test rax, rax
    jz short lazy_133
    jmp rax
lazy_133:
    mov r10d, 133
    jmp proxy_lazy_dispatch
proxy_stub_133 ENDP
PUBLIC proxy_stub_134
proxy_stub_134 PROC
    mov rax, QWORD PTR [g_winmm_procs + 1072]
    test rax, rax
    jz short lazy_134
    jmp rax
lazy_134:
    mov r10d, 134
    jmp proxy_lazy_dispatch
proxy_stub_134 ENDP
PUBLIC proxy_stub_135
proxy_stub_135 PROC
    mov rax, QWORD PTR [g_winmm_procs + 1080]
    test rax, rax
    jz short lazy_135
    jmp rax
lazy_135:
    mov r10d, 135
    jmp proxy_lazy_dispatch
proxy_stub_135 ENDP
PUBLIC proxy_stub_136
proxy_stub_136 PROC
    mov rax, QWORD PTR [g_winmm_procs + 1088]
    test rax, rax
    jz short lazy_136
    jmp rax
lazy_136:
    mov r10d, 136
    jmp proxy_lazy_dispatch
proxy_stub_136 ENDP
PUBLIC proxy_stub_137
proxy_stub_137 PROC
    mov rax, QWORD PTR [g_winmm_procs + 1096]
    test rax, rax
    jz short lazy_137
    jmp rax
lazy_137:
    mov r10d, 137
    jmp proxy_lazy_dispatch
proxy_stub_137 ENDP
PUBLIC proxy_stub_138
proxy_stub_138 PROC
    mov rax, QWORD PTR [g_winmm_procs + 1104]
    test rax, rax
    jz short lazy_138
    jmp rax
lazy_138:
    mov r10d, 138
    jmp proxy_lazy_dispatch
proxy_stub_138 ENDP
PUBLIC proxy_stub_139
proxy_stub_139 PROC
    mov rax, QWORD PTR [g_winmm_procs + 1112]
    test rax, rax
    jz short lazy_139
    jmp rax
lazy_139:
    mov r10d, 139
    jmp proxy_lazy_dispatch
proxy_stub_139 ENDP
PUBLIC proxy_stub_140
proxy_stub_140 PROC
    mov rax, QWORD PTR [g_winmm_procs + 1120]
    test rax, rax
    jz short lazy_140
    jmp rax
lazy_140:
    mov r10d, 140
    jmp proxy_lazy_dispatch
proxy_stub_140 ENDP
PUBLIC proxy_stub_141
proxy_stub_141 PROC
    mov rax, QWORD PTR [g_winmm_procs + 1128]
    test rax, rax
    jz short lazy_141
    jmp rax
lazy_141:
    mov r10d, 141
    jmp proxy_lazy_dispatch
proxy_stub_141 ENDP
PUBLIC proxy_stub_142
proxy_stub_142 PROC
    mov rax, QWORD PTR [g_winmm_procs + 1136]
    test rax, rax
    jz short lazy_142
    jmp rax
lazy_142:
    mov r10d, 142
    jmp proxy_lazy_dispatch
proxy_stub_142 ENDP
PUBLIC proxy_stub_143
proxy_stub_143 PROC
    mov rax, QWORD PTR [g_winmm_procs + 1144]
    test rax, rax
    jz short lazy_143
    jmp rax
lazy_143:
    mov r10d, 143
    jmp proxy_lazy_dispatch
proxy_stub_143 ENDP
PUBLIC proxy_stub_144
proxy_stub_144 PROC
    mov rax, QWORD PTR [g_winmm_procs + 1152]
    test rax, rax
    jz short lazy_144
    jmp rax
lazy_144:
    mov r10d, 144
    jmp proxy_lazy_dispatch
proxy_stub_144 ENDP
PUBLIC proxy_stub_145
proxy_stub_145 PROC
    mov rax, QWORD PTR [g_winmm_procs + 1160]
    test rax, rax
    jz short lazy_145
    jmp rax
lazy_145:
    mov r10d, 145
    jmp proxy_lazy_dispatch
proxy_stub_145 ENDP
PUBLIC proxy_stub_146
proxy_stub_146 PROC
    mov rax, QWORD PTR [g_winmm_procs + 1168]
    test rax, rax
    jz short lazy_146
    jmp rax
lazy_146:
    mov r10d, 146
    jmp proxy_lazy_dispatch
proxy_stub_146 ENDP
PUBLIC proxy_stub_147
proxy_stub_147 PROC
    mov rax, QWORD PTR [g_winmm_procs + 1176]
    test rax, rax
    jz short lazy_147
    jmp rax
lazy_147:
    mov r10d, 147
    jmp proxy_lazy_dispatch
proxy_stub_147 ENDP
PUBLIC proxy_stub_148
proxy_stub_148 PROC
    mov rax, QWORD PTR [g_winmm_procs + 1184]
    test rax, rax
    jz short lazy_148
    jmp rax
lazy_148:
    mov r10d, 148
    jmp proxy_lazy_dispatch
proxy_stub_148 ENDP
PUBLIC proxy_stub_149
proxy_stub_149 PROC
    mov rax, QWORD PTR [g_winmm_procs + 1192]
    test rax, rax
    jz short lazy_149
    jmp rax
lazy_149:
    mov r10d, 149
    jmp proxy_lazy_dispatch
proxy_stub_149 ENDP
PUBLIC proxy_stub_150
proxy_stub_150 PROC
    mov rax, QWORD PTR [g_winmm_procs + 1200]
    test rax, rax
    jz short lazy_150
    jmp rax
lazy_150:
    mov r10d, 150
    jmp proxy_lazy_dispatch
proxy_stub_150 ENDP
PUBLIC proxy_stub_151
proxy_stub_151 PROC
    mov rax, QWORD PTR [g_winmm_procs + 1208]
    test rax, rax
    jz short lazy_151
    jmp rax
lazy_151:
    mov r10d, 151
    jmp proxy_lazy_dispatch
proxy_stub_151 ENDP
PUBLIC proxy_stub_152
proxy_stub_152 PROC
    mov rax, QWORD PTR [g_winmm_procs + 1216]
    test rax, rax
    jz short lazy_152
    jmp rax
lazy_152:
    mov r10d, 152
    jmp proxy_lazy_dispatch
proxy_stub_152 ENDP
PUBLIC proxy_stub_153
proxy_stub_153 PROC
    mov rax, QWORD PTR [g_winmm_procs + 1224]
    test rax, rax
    jz short lazy_153
    jmp rax
lazy_153:
    mov r10d, 153
    jmp proxy_lazy_dispatch
proxy_stub_153 ENDP
PUBLIC proxy_stub_154
proxy_stub_154 PROC
    mov rax, QWORD PTR [g_winmm_procs + 1232]
    test rax, rax
    jz short lazy_154
    jmp rax
lazy_154:
    mov r10d, 154
    jmp proxy_lazy_dispatch
proxy_stub_154 ENDP
PUBLIC proxy_stub_155
proxy_stub_155 PROC
    mov rax, QWORD PTR [g_winmm_procs + 1240]
    test rax, rax
    jz short lazy_155
    jmp rax
lazy_155:
    mov r10d, 155
    jmp proxy_lazy_dispatch
proxy_stub_155 ENDP
PUBLIC proxy_stub_156
proxy_stub_156 PROC
    mov rax, QWORD PTR [g_winmm_procs + 1248]
    test rax, rax
    jz short lazy_156
    jmp rax
lazy_156:
    mov r10d, 156
    jmp proxy_lazy_dispatch
proxy_stub_156 ENDP
PUBLIC proxy_stub_157
proxy_stub_157 PROC
    mov rax, QWORD PTR [g_winmm_procs + 1256]
    test rax, rax
    jz short lazy_157
    jmp rax
lazy_157:
    mov r10d, 157
    jmp proxy_lazy_dispatch
proxy_stub_157 ENDP
PUBLIC proxy_stub_158
proxy_stub_158 PROC
    mov rax, QWORD PTR [g_winmm_procs + 1264]
    test rax, rax
    jz short lazy_158
    jmp rax
lazy_158:
    mov r10d, 158
    jmp proxy_lazy_dispatch
proxy_stub_158 ENDP
PUBLIC proxy_stub_159
proxy_stub_159 PROC
    mov rax, QWORD PTR [g_winmm_procs + 1272]
    test rax, rax
    jz short lazy_159
    jmp rax
lazy_159:
    mov r10d, 159
    jmp proxy_lazy_dispatch
proxy_stub_159 ENDP
PUBLIC proxy_stub_160
proxy_stub_160 PROC
    mov rax, QWORD PTR [g_winmm_procs + 1280]
    test rax, rax
    jz short lazy_160
    jmp rax
lazy_160:
    mov r10d, 160
    jmp proxy_lazy_dispatch
proxy_stub_160 ENDP
PUBLIC proxy_stub_161
proxy_stub_161 PROC
    mov rax, QWORD PTR [g_winmm_procs + 1288]
    test rax, rax
    jz short lazy_161
    jmp rax
lazy_161:
    mov r10d, 161
    jmp proxy_lazy_dispatch
proxy_stub_161 ENDP
PUBLIC proxy_stub_162
proxy_stub_162 PROC
    mov rax, QWORD PTR [g_winmm_procs + 1296]
    test rax, rax
    jz short lazy_162
    jmp rax
lazy_162:
    mov r10d, 162
    jmp proxy_lazy_dispatch
proxy_stub_162 ENDP
PUBLIC proxy_stub_163
proxy_stub_163 PROC
    mov rax, QWORD PTR [g_winmm_procs + 1304]
    test rax, rax
    jz short lazy_163
    jmp rax
lazy_163:
    mov r10d, 163
    jmp proxy_lazy_dispatch
proxy_stub_163 ENDP
PUBLIC proxy_stub_164
proxy_stub_164 PROC
    mov rax, QWORD PTR [g_winmm_procs + 1312]
    test rax, rax
    jz short lazy_164
    jmp rax
lazy_164:
    mov r10d, 164
    jmp proxy_lazy_dispatch
proxy_stub_164 ENDP
PUBLIC proxy_stub_165
proxy_stub_165 PROC
    mov rax, QWORD PTR [g_winmm_procs + 1320]
    test rax, rax
    jz short lazy_165
    jmp rax
lazy_165:
    mov r10d, 165
    jmp proxy_lazy_dispatch
proxy_stub_165 ENDP
PUBLIC proxy_stub_166
proxy_stub_166 PROC
    mov rax, QWORD PTR [g_winmm_procs + 1328]
    test rax, rax
    jz short lazy_166
    jmp rax
lazy_166:
    mov r10d, 166
    jmp proxy_lazy_dispatch
proxy_stub_166 ENDP
PUBLIC proxy_stub_167
proxy_stub_167 PROC
    mov rax, QWORD PTR [g_winmm_procs + 1336]
    test rax, rax
    jz short lazy_167
    jmp rax
lazy_167:
    mov r10d, 167
    jmp proxy_lazy_dispatch
proxy_stub_167 ENDP
PUBLIC proxy_stub_168
proxy_stub_168 PROC
    mov rax, QWORD PTR [g_winmm_procs + 1344]
    test rax, rax
    jz short lazy_168
    jmp rax
lazy_168:
    mov r10d, 168
    jmp proxy_lazy_dispatch
proxy_stub_168 ENDP
PUBLIC proxy_stub_169
proxy_stub_169 PROC
    mov rax, QWORD PTR [g_winmm_procs + 1352]
    test rax, rax
    jz short lazy_169
    jmp rax
lazy_169:
    mov r10d, 169
    jmp proxy_lazy_dispatch
proxy_stub_169 ENDP
PUBLIC proxy_stub_170
proxy_stub_170 PROC
    mov rax, QWORD PTR [g_winmm_procs + 1360]
    test rax, rax
    jz short lazy_170
    jmp rax
lazy_170:
    mov r10d, 170
    jmp proxy_lazy_dispatch
proxy_stub_170 ENDP
PUBLIC proxy_stub_171
proxy_stub_171 PROC
    mov rax, QWORD PTR [g_winmm_procs + 1368]
    test rax, rax
    jz short lazy_171
    jmp rax
lazy_171:
    mov r10d, 171
    jmp proxy_lazy_dispatch
proxy_stub_171 ENDP
PUBLIC proxy_stub_172
proxy_stub_172 PROC
    mov rax, QWORD PTR [g_winmm_procs + 1376]
    test rax, rax
    jz short lazy_172
    jmp rax
lazy_172:
    mov r10d, 172
    jmp proxy_lazy_dispatch
proxy_stub_172 ENDP
PUBLIC proxy_stub_173
proxy_stub_173 PROC
    mov rax, QWORD PTR [g_winmm_procs + 1384]
    test rax, rax
    jz short lazy_173
    jmp rax
lazy_173:
    mov r10d, 173
    jmp proxy_lazy_dispatch
proxy_stub_173 ENDP
PUBLIC proxy_stub_174
proxy_stub_174 PROC
    mov rax, QWORD PTR [g_winmm_procs + 1392]
    test rax, rax
    jz short lazy_174
    jmp rax
lazy_174:
    mov r10d, 174
    jmp proxy_lazy_dispatch
proxy_stub_174 ENDP
PUBLIC proxy_stub_175
proxy_stub_175 PROC
    mov rax, QWORD PTR [g_winmm_procs + 1400]
    test rax, rax
    jz short lazy_175
    jmp rax
lazy_175:
    mov r10d, 175
    jmp proxy_lazy_dispatch
proxy_stub_175 ENDP
PUBLIC proxy_stub_176
proxy_stub_176 PROC
    mov rax, QWORD PTR [g_winmm_procs + 1408]
    test rax, rax
    jz short lazy_176
    jmp rax
lazy_176:
    mov r10d, 176
    jmp proxy_lazy_dispatch
proxy_stub_176 ENDP
PUBLIC proxy_stub_177
proxy_stub_177 PROC
    mov rax, QWORD PTR [g_winmm_procs + 1416]
    test rax, rax
    jz short lazy_177
    jmp rax
lazy_177:
    mov r10d, 177
    jmp proxy_lazy_dispatch
proxy_stub_177 ENDP
PUBLIC proxy_stub_178
proxy_stub_178 PROC
    mov rax, QWORD PTR [g_winmm_procs + 1424]
    test rax, rax
    jz short lazy_178
    jmp rax
lazy_178:
    mov r10d, 178
    jmp proxy_lazy_dispatch
proxy_stub_178 ENDP
PUBLIC proxy_stub_179
proxy_stub_179 PROC
    mov rax, QWORD PTR [g_winmm_procs + 1432]
    test rax, rax
    jz short lazy_179
    jmp rax
lazy_179:
    mov r10d, 179
    jmp proxy_lazy_dispatch
proxy_stub_179 ENDP
PUBLIC proxy_stub_180
proxy_stub_180 PROC
    mov rax, QWORD PTR [g_winmm_procs + 1440]
    test rax, rax
    jz short lazy_180
    jmp rax
lazy_180:
    mov r10d, 180
    jmp proxy_lazy_dispatch
proxy_stub_180 ENDP
END
