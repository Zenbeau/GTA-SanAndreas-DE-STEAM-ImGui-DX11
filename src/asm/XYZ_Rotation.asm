.data

.code
ALIGN 16

EXTERN moduleBase : QWORD
EXTERN vFly_Flag : BYTE
EXTERN controllerVehicleFlyActive : BYTE
EXTERN JumpBack7 : QWORD
EXTERN conditionaljumpC : QWORD

VehicleFlyRotation PROC
newmemH:
	cmp byte ptr [vFly_Flag], 0
	je codeH
	cmp byte ptr [controllerVehicleFlyActive], 0
	je codeH
	push rsi
	mov rsi, [moduleBase]
	mov rsi, [rsi + 53EB720h]
	test rsi, rsi
	je notOccupied
	test dword ptr [rsi+634h], 100h
	je notOccupied
	cmp rcx, [rsi+7C8h]
	pop rsi
	jne codeH
	; Flight yaw is supplied by SetLevelVehicleHeading. Discard accumulated
	; physics turn velocity so pitch/roll cannot topple the controlled car
	; and old spin cannot resume when flight is disabled.
	mov dword ptr [rcx+88h], 0
	mov dword ptr [rcx+8Ch], 0
	mov dword ptr [rcx+90h], 0
	ret

notOccupied:
	pop rsi
	jmp codeH

codeH:
    sub rsp,048h
	test dword ptr [rcx+78h],00002000h
	je conditionC
	xor eax,eax
    jmp [JumpBack7]

conditionC:
    jmp qword ptr [conditionaljumpC]

VehicleFlyRotation ENDP
END
