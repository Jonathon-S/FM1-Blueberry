/* SPDX-License-Identifier: GPL-3.0-only */
#pragma once
/* Physical storage only. Logical tracks, musical quotas and CPU budgets are
 * deliberately absent. The allocator supplies stable physical IDs 0..63. */
#define A_MAP_PHYSICAL_SLOTS 64u
#ifndef A_MAP_POOL_CAPACITY
#define A_MAP_POOL_CAPACITY 22u
#endif
_Static_assert(A_MAP_POOL_CAPACITY>0 && A_MAP_POOL_CAPACITY<=64,"bounded byte handles");
typedef struct {
    uint32_t generation;
    uint8_t handles[A_MAP_PHYSICAL_SLOTS],owners[A_MAP_POOL_CAPACITY];
} a_map_pool_t;
typedef struct {a_map_pool_t next;uint32_t generation;} a_map_pool_token_t;
enum a_map_pool_result {A_MAP_POOL_INVALID=-2,A_MAP_POOL_STALE=-1,A_MAP_POOL_FULL=0,A_MAP_POOL_READY=1};

static int a_map_pool_valid(const a_map_pool_t *state)
{
    if(!state)return 0;
    for(unsigned p=0;p<A_MAP_PHYSICAL_SLOTS;p++)if(state->handles[p]) {
        unsigned h=state->handles[p]-1u;
        if(h>=A_MAP_POOL_CAPACITY || state->owners[h]!=p+1u)return 0;
    }
    for(unsigned h=0;h<A_MAP_POOL_CAPACITY;h++)if(state->owners[h]) {
        unsigned p=state->owners[h]-1u;
        if(p>=A_MAP_PHYSICAL_SLOTS || state->handles[p]!=h+1u)return 0;
    }
    return 1;
}
/* releasable comes from the physical allocator's actual ended/owned-replaced
 * slot checks, never from a requested COUNT or CPU estimate. Active foreign,
 * released-but-live, and accepted-pending slots are not releasable.
 * add+retire on the same ID retains its existing handle for an owned retrigger.
 * All failures leave the live table and output token byte-for-byte unchanged. */
static int a_map_pool_prepare(const a_map_pool_t *state,uint64_t add,uint64_t retire,
                             uint64_t releasable,a_map_pool_token_t *token)
{
    if(!token || !a_map_pool_valid(state) || (retire&~releasable))return A_MAP_POOL_INVALID;
    a_map_pool_token_t next={.next=*state,.generation=state->generation};
    uint64_t free_handles=0;
    for(unsigned h=0;h<A_MAP_POOL_CAPACITY;h++)if(!next.next.owners[h])free_handles|=UINT64_C(1)<<h;
    for(unsigned p=0;p<A_MAP_PHYSICAL_SLOTS;p++)if((retire&~add)&(UINT64_C(1)<<p)) {
        unsigned h=next.next.handles[p];
        if(h){next.next.owners[h-1u]=0;next.next.handles[p]=0;free_handles|=UINT64_C(1)<<(h-1u);}
    }
    for(unsigned p=0;p<A_MAP_PHYSICAL_SLOTS;p++)if((add&(UINT64_C(1)<<p)) && !next.next.handles[p]) {
        if(!free_handles)return A_MAP_POOL_FULL;
        unsigned h=(unsigned)__builtin_ctzll(free_handles);free_handles&=free_handles-1u;
        next.next.handles[p]=(uint8_t)(h+1u);next.next.owners[h]=(uint8_t)(p+1u);
    }
    next.next.generation=state->generation+1u;*token=next;return A_MAP_POOL_READY;
}
static int a_map_pool_validate(const a_map_pool_t *state,const a_map_pool_token_t *token)
{
    if(!state || !token || !a_map_pool_valid(state) || !a_map_pool_valid(&token->next))return A_MAP_POOL_INVALID;
    if(token->generation!=state->generation || token->next.generation!=state->generation+1u)return A_MAP_POOL_STALE;
    return A_MAP_POOL_READY;
}
/* Commit is BEFORE voice/glide/stack/fold changes in the same quiescent CPU0
 * boundary as validation. There is no pending token across a physical swap.
 * Caller keeps live old handles in PREPARE; only proven retired handles leave.
 * Cancellation before commit merely discards the stack token. */
static int a_map_pool_commit(a_map_pool_t *state,const a_map_pool_token_t *token)
{
    int result=a_map_pool_validate(state,token);
    if(result!=A_MAP_POOL_READY)return result;
    *state=token->next;return A_MAP_POOL_READY;
}
/* Only for a real swap of physical DSP storage, after any admission token has
 * been consumed. Reordering logical track ID lists MUST NOT call this. */
static int a_map_pool_swap(a_map_pool_t *state,unsigned a,unsigned b)
{
    if(a>=A_MAP_PHYSICAL_SLOTS || b>=A_MAP_PHYSICAL_SLOTS || !a_map_pool_valid(state))return A_MAP_POOL_INVALID;
    if(a==b)return A_MAP_POOL_READY;
    unsigned x=state->handles[a],y=state->handles[b];
    state->handles[a]=(uint8_t)y;state->handles[b]=(uint8_t)x;
    if(x)state->owners[x-1u]=(uint8_t)(b+1u);
    if(y)state->owners[y-1u]=(uint8_t)(a+1u);
    state->generation++;return A_MAP_POOL_READY;
}
