.data

.code
ALIGN 16

;EXTERN waypoint_Flag : BYTE
EXTERN JumpBack4 : QWORD
EXTERN waypointBase : QWORD

Waypoints PROC
newmemD:
	;cmp byte ptr [waypoint_Flag], 0
	;je codeD
	push rbx
    lea rbx,[rax+rcx*8+08]
    mov [waypointBase],rbx
    pop rbx

codeD:
    movss xmm9,dword ptr [rax+rcx*8+08]
    movss xmm8,dword ptr [rax+rcx*8+0Ch]
    jmp [JumpBack4]

Waypoints ENDP
END