import asyncio

RINGS = 250
NODES = 2000
STEPS = 3 * NODES + 7
MOD = 65521


class Node:
    def __init__(self, id_, val):
        self.id = id_
        self.val = val
        self.next = None


def build(ring):
    first_id = ring * NODES
    head = Node(first_id, first_id % 97)
    tail = head
    for pos in range(1, NODES):
        node_id = ring * NODES + pos
        node = Node(node_id, node_id % 97)
        tail.next = node
        tail = node
    tail.next = head
    return head


def walk(head, total):
    cur = head
    for _step in range(STEPS):
        total = (total + cur.val) % MOD
        cur = cur.next
    return total


async def main():
    slot = None
    total = 0
    steps = 0
    for ring in range(RINGS):
        slot = build(ring)
        total = walk(slot, total)
        steps += STEPS
        slot = None
        await asyncio.sleep(0)
        await asyncio.sleep(0)
        await asyncio.sleep(0)
    print(total)
    print(steps)


if __name__ == "__main__":
    asyncio.run(main())
