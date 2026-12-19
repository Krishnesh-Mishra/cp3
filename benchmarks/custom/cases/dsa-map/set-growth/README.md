# Set growth

Insert 200,000 distinct native integers into a set. Check each integer for membership in a second pass and sum the keys found. Every entry prints `200000` and `19999900000`.

The workload measures bulk insertion into an empty hash-based set and repeated successful lookups. Entries use their language's standard hash set or an equivalent hash map with boolean values. Implementations with a capacity API reserve for the known count.
