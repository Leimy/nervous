.text
// Input: x0 -> { node, key, maximum steps }. Return number of descents.
ldr x1,[x0]
ldr x2,[x0,#8]
ldr x3,[x0,#16]
mov x4,#0
loop:
cbz x1,done
tst x1,#3
b.ne done
ldr x5,[x1]
cmp x5,#1281
b.ne done
ldr x6,[x1,#8]
and x7,x6,#3
cmp x7,#1
b.ne done
cmp x2,x6
b.eq done
ldr x7,[x1,#32]
ldr x8,[x1,#40]
csel x1,x7,x8,lt
add x4,x4,#1
cmp x4,x3
b.lo loop
done:
str x1,[x0]
mov x0,x4
ret
