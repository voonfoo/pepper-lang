"""Stress Test: Dijkstra's Shortest Path (Python equivalent of stress_dijkstra.poodle)
Runs Dijkstra on dense weighted graphs of increasing size.
Use `time python3 stress_dijkstra.py` to benchmark.
"""

INF = 999999


def build_grid_graph(w, h):
    n = w * h
    adj_count = []
    total_edges = 0
    for i in range(n):
        x = i % w
        y = i // w
        count = 0
        if y > 0:
            count += 1
        if y < h - 1:
            count += 1
        if x > 0:
            count += 1
        if x < w - 1:
            count += 1
        adj_count.append(count)
        total_edges += count

    adj_start = []
    running = 0
    for i in range(n):
        adj_start.append(running)
        running += adj_count[i]

    edge_to = [0] * total_edges
    edge_wt = [0] * total_edges

    for i in range(n):
        x = i % w
        y = i // w
        slot = adj_start[i]
        if y > 0:
            edge_to[slot] = (y - 1) * w + x
            edge_wt[slot] = (i * 7 + 3) % 10 + 1
            slot += 1
        if y < h - 1:
            edge_to[slot] = (y + 1) * w + x
            edge_wt[slot] = (i * 13 + 5) % 10 + 1
            slot += 1
        if x > 0:
            edge_to[slot] = y * w + (x - 1)
            edge_wt[slot] = (i * 11 + 7) % 10 + 1
            slot += 1
        if x < w - 1:
            edge_to[slot] = y * w + (x + 1)
            edge_wt[slot] = (i * 17 + 11) % 10 + 1
            slot += 1

    return n, edge_to, edge_wt, adj_start, adj_count


def dijkstra(n, edge_to, edge_wt, adj_start, adj_count, source):
    dist = [INF] * n
    visited = [0] * n
    dist[source] = 0

    for _ in range(n):
        u = -1
        best = INF
        for i in range(n):
            if visited[i] == 0 and dist[i] < best:
                best = dist[i]
                u = i

        if u == -1:
            break

        visited[u] = 1

        start = adj_start[u]
        count = adj_count[u]
        for i in range(count):
            v = edge_to[start + i]
            w = edge_wt[start + i]
            new_dist = dist[u] + w
            if new_dist < dist[v]:
                dist[v] = new_dist

    return dist


def run_benchmark(w, h, num_sources):
    n = w * h
    print(f"  Building {w}x{h} grid graph ({n} nodes)...")
    n, et, ew, adj_s, adj_c = build_grid_graph(w, h)

    print(f"  Running Dijkstra from {num_sources} sources...")
    total_dist = 0
    unreachable = 0
    for src in range(num_sources):
        source = src * (n // num_sources)
        dist = dijkstra(n, et, ew, adj_s, adj_c, source)

        target = n - 1
        if dist[target] < INF:
            total_dist += dist[target]
        else:
            unreachable += 1

    print(f"  Total distance to far corner: {total_dist}")
    if unreachable > 0:
        print(f"  Unreachable targets: {unreachable}")


print("=== Dijkstra Stress Test ===")
print()

# Small: 40x40 = 1600 nodes, 10 sources
print("Small (40x40, 10 sources):")
run_benchmark(40, 40, 10)
print()

# Medium: 60x60 = 3600 nodes, 5 sources
print("Medium (60x60, 5 sources):")
run_benchmark(60, 60, 5)
print()

# Large: 80x80 = 6400 nodes, 3 sources
print("Large (80x80, 3 sources):")
run_benchmark(80, 80, 3)
print()

# XL: 100x100 = 10000 nodes, single source
print("XL (100x100, 1 source):")
run_benchmark(100, 100, 1)

print()
print("=== Done ===")
