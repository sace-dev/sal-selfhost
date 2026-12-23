#ifndef SAL_RT_CHAN_H
#define SAL_RT_CHAN_H
#include <stdint.h>

typedef struct SalChannel SalChannel;

// A new channel has one sender and one receiver. Close each end once, and only
// when nobody uses it any more. The last one frees the channel. Capacity zero
// makes a sender wait for its receiver. Values are handles, which the channel
// shares between threads and releases if nobody receives them. A plain channel
// carries words that are not handles.
enum { SAL_CHANNEL_CANCELLED = -1, SAL_CHANNEL_CLOSED = 0, SAL_CHANNEL_DONE = 1 };
SalChannel *sal_rt_chan_new(int64_t capacity);
SalChannel *sal_rt_chan_new_plain(int64_t capacity);
SalChannel *sal_rt_chan_clone_sender(SalChannel *channel);
void sal_rt_chan_close_sender(SalChannel *channel);
void sal_rt_chan_close_receiver(SalChannel *channel);
// Closes both ends of a channel that was never cloned.
void sal_rt_chan_drop(SalChannel *channel);
// Only a send that is done takes the value. Receivers still get all values that
// were sent before the last sender closed. The output is zero if none came.
int64_t sal_rt_chan_send(SalChannel *channel, int64_t value);
int64_t sal_rt_chan_recv(SalChannel *channel, int64_t *output);

typedef enum { SAL_ARM_RECEIVE, SAL_ARM_SEND, SAL_ARM_AFTER, SAL_ARM_CANCELLED } SalArmKind;
typedef struct SalSelectArm {
    int64_t kind;
    SalChannel *channel;
    int64_t value;  // The value to send, the one received, or milliseconds to wait.
    int64_t status; // Whether the arm that won is done or found its channel closed.
    struct WaitQueue *queue; // The rest belongs to the runtime.
    struct SelectWaiter *waiter;
    struct SalSelectArm *earlier, *later;
} SalSelectArm;
_Static_assert(sizeof(SalSelectArm) == 64, "compiled code lays out the arms");

// Waits until one arm can go ahead, does it and returns its index. The search
// for a ready arm starts at a random one, so none can starve. After zero
// milliseconds means not to wait. A cancelled caller gets its cancelled arm, or
// -1 without one. It is also -1, with a trap, if a value can't be shared, a
// timeout can't start, or an arm has no channel or a kind that isn't listed.
int64_t sal_rt_select(SalSelectArm *arms, int64_t count);

#endif
