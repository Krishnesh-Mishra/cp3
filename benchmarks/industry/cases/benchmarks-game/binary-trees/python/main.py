import sys
class Node:
    __slots__ = ('left', 'right')
    def __init__(self, left=None, right=None):
        self.left, self.right = left, right
def build(depth):
    return Node(build(depth-1), build(depth-1)) if depth else Node()
def count(node):
    return 1 + count(node.left) + count(node.right) if node.left else 1
maximum = max(6, int(sys.argv[1]))
stretch = maximum+1
print(f"stretch tree of depth {stretch}\t check: {count(build(stretch))}")
long_lived = build(maximum)
for depth in range(4, maximum+1, 2):
    iterations = 1 << (maximum-depth+4)
    total = sum(count(build(depth)) for _ in range(iterations))
    print(f"{iterations}\t trees of depth {depth}\t check: {total}")
print(f"long lived tree of depth {maximum}\t check: {count(long_lived)}")
