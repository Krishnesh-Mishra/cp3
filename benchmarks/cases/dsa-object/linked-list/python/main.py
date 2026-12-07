NODES = 500_000
PASSES = 4
MOD = 65521


class Node:
    def __init__(self, value):
        self.value = value
        self.next = None


def build():
    head = None
    tail = None
    for i in range(NODES):
        node = Node(((i * 31 + 7) % 10007) + 1)
        if tail is None:
            head = node
        else:
            tail.next = node
        tail = node
    return head


def fold(head):
    hash = 0
    cur = head
    while cur is not None:
        hash = (hash * 31 + cur.value) % MOD
        cur = cur.next
    return hash


def reverse(head):
    prev = None
    cur = head
    while cur is not None:
        next_node = cur.next
        cur.next = prev
        prev = cur
        cur = next_node
    return prev


def main():
    head = build()
    total = 0
    for _pass in range(PASSES):
        total = (total * 31 + fold(head)) % MOD
        head = reverse(head)
        total = (total * 31 + fold(head)) % MOD
    print(NODES)
    print(total)


if __name__ == "__main__":
    main()
