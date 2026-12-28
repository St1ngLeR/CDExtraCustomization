// These callbacks are implemented by XPushTex.h in the main translation unit.
extern "C" unsigned int __cdecl PushTexGetGarageShadowOverlayTextureId();
extern "C" void __cdecl PushTexBeginGarageShadowOverlayDraw(unsigned int callerReturn);
extern "C" unsigned int __cdecl PushTexGetGarageShadowOverlayDrawReturn();
extern "C" void __cdecl PushTexEndGarageShadowOverlayDraw();
extern "C" unsigned int __cdecl PushTexPrepareGarageShadowOverlayQuad();
extern "C" void __cdecl PushTexMarkGarageShadowOverlayQuadPending();
extern "C" void __cdecl PushTexCompleteGarageShadowOverlayQueue();

// Crashday's native projected-quad renderer. This file is compiled only for Win32.
static unsigned int gPushTexNativeGarageShadowQuadDrawAddress = 0x0061AB30;
// Native renderer queue consumer; pending vertex records remain live until this function drains them.
static unsigned int gPushTexNativeGarageQueueFlushAddress = 0x00623CF0;
extern "C" void PushTexGarageShadowQuadNativeReturned();
static unsigned int gPushTexGarageShadowQuadNativeReturnedAddress =
    reinterpret_cast<unsigned int>(&PushTexGarageShadowQuadNativeReturned);

extern "C" __declspec(naked) void PushTexGarageShadowQuadOverlayDraw()
{
    __asm
    {
        pushfd
        pushad
        // After PUSHFD + PUSHAD, the original CALL return address is +0x24.
        mov eax, dword ptr [esp + 024h]
        push eax
        call PushTexBeginGarageShadowOverlayDraw
        add esp, 4
        popad
        popfd

        // Install the continuation while preserving EAX and the original stack args.
        push eax
        mov eax, dword ptr [gPushTexGarageShadowQuadNativeReturnedAddress]
        mov dword ptr [esp + 4], eax
        pop eax

        // Do not touch EAX/EDX/ECX/EBX or the original a5..a10 stack args.
        // Native sub_61AB30 returns here with its normal RET 0x18 cleanup.
        jmp dword ptr [gPushTexNativeGarageShadowQuadDrawAddress]
    }
}

extern "C" __declspec(naked) void PushTexGarageShadowQuadNativeReturned()
{
    __asm
    {
        // sub_61AB30 has returned with its native result in EAX and with the
        // caller-visible register state expected by the next native operation.
        // In particular, the following sub_623CF0 call site relies on ECX
        // surviving the sub_61AB30 call. The overlay helpers and second draw
        // must therefore be completely transparent to every caller register.
        pushfd
        pushad
        sub esp, 06Ch
        fnsave [esp]

        call PushTexGetGarageShadowOverlayTextureId
        cmp ax, 0FFFFh
        je no_overlay
        movzx edi, ax

        // Allocate/prepare the TLS copy. It retains the exact native quad
        // geometry and UVs, but has white vertex tint in its own +0x20/+24/+28.
        // The queue keeps this pointer until sub_623CF0 consumes the command.
        call PushTexPrepareGarageShadowOverlayQuad
        mov ebx, eax

        // Keep native sub_61AB30 arguments and descriptor mode unchanged.
        // Only EBX/a4 now points at the independent white-tint quad copy.
        push 0
        push 03F800000h
        push 0
        push edi
        push 078E590h
        push 078E510h
        mov eax, dword ptr ds:[007CF700h]
        mov edx, 2
        mov ecx, 4
        call dword ptr [gPushTexNativeGarageShadowQuadDrawAddress]

        // The mode-2 draw is queued. Do not recycle the copy until a wrapped
        // native sub_623CF0 call drains the command (or the next draw forces it).
        pushfd
        pushad
        call PushTexMarkGarageShadowOverlayQuadPending
        popad
        popfd

    no_overlay:
        // Pop the preview frame and save its native caller return address into
        // PUSHAD's ignored saved-ESP slot. This slot is at [esp+0x78] while the
        // 0x6C-byte x87 image is allocated. After POPAD/POPFD, it remains at
        // [esp-0x18], allowing RET without borrowing or changing a GPR.
        call PushTexGetGarageShadowOverlayDrawReturn
        mov dword ptr [esp + 078h], eax
        call PushTexEndGarageShadowOverlayDraw

        frstor [esp]
        add esp, 06Ch
        popad
        popfd
        push dword ptr [esp - 018h]
        ret
    }
}


// Native render-queue wrapper: queued mode-2 commands retain the vertex-record
// pointer, so the overlay copy is marked reusable only after sub_623CF0 returns.
extern "C" __declspec(naked) void PushTexGarageRenderQueueFlush()
{
    __asm
    {
        call dword ptr [gPushTexNativeGarageQueueFlushAddress]
        push eax
        sub esp, 06Ch
        fnsave [esp]
        pushfd
        pushad
        call PushTexCompleteGarageShadowOverlayQueue
        popad
        popfd
        frstor [esp]
        add esp, 06Ch
        pop eax
        ret
    }
}

// Drain the renderer queue before a subsequent garage draw overwrites the
// shared native quad or reuses the thread-local overlay copy.
extern "C" __declspec(naked) void PushTexFlushPendingGarageShadowQueue()
{
    __asm
    {
        pushfd
        pushad
        sub esp, 06Ch
        fnsave [esp]
        mov eax, dword ptr ds:[007CF700h]
        xor ecx, ecx
        call dword ptr [gPushTexNativeGarageQueueFlushAddress]
        call PushTexCompleteGarageShadowOverlayQueue
        frstor [esp]
        add esp, 06Ch
        popad
        popfd
        ret
    }
}
