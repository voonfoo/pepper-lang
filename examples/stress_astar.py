"""Stress Test: A* Pathfinding (Python equivalent of stress_astar.poodle)
Runs A* on increasingly large grids with walls.
Use `time python3 stress_astar.py` to benchmark.
"""

SMALL = 200
MEDIUM = 300
LARGE = 400


def heuristic(a, b, w):
    return abs(a % w - b % w) + abs(a // w - b // w)


def find_min(open_set, f_score):
    best = 0
    best_f = f_score[open_set[0]]
    for i in range(1, len(open_set)):
        f = f_score[open_set[i]]
        if f < best_f:
            best_f = f
            best = i
    return best


def remove_at(arr, idx):
    result = []
    for i in range(len(arr)):
        if i != idx:
            result.append(arr[i])
    return result


def contains(arr, val):
    for i in range(len(arr)):
        if arr[i] == val:
            return True
    return False


def get_neighbors(idx, grid, w, h):
    x = idx % w
    y = idx // w
    neighbors = []
    if y > 0:
        if grid[(y - 1) * w + x] == 0:
            neighbors.append((y - 1) * w + x)
    if y < h - 1:
        if grid[(y + 1) * w + x] == 0:
            neighbors.append((y + 1) * w + x)
    if x > 0:
        if grid[y * w + (x - 1)] == 0:
            neighbors.append(y * w + (x - 1))
    if x < w - 1:
        if grid[y * w + (x + 1)] == 0:
            neighbors.append(y * w + (x + 1))
    return neighbors


def reconstruct_path(came_from, current):
    length = 0
    node = current
    while node != -1:
        length += 1
        node = came_from[node]
    return length


def astar(grid, w, h, start, goal):
    size = w * h
    g_score = [9999] * size
    f_score = [9999] * size
    came_from = [-1] * size
    closed = [0] * size

    g_score[start] = 0
    f_score[start] = heuristic(start, goal, w)
    open_set = [start]

    while len(open_set) > 0:
        best_idx = find_min(open_set, f_score)
        current = open_set[best_idx]

        if current == goal:
            return reconstruct_path(came_from, current)

        open_set = remove_at(open_set, best_idx)
        closed[current] = 1

        neighbors = get_neighbors(current, grid, w, h)
        for i in range(len(neighbors)):
            neighbor = neighbors[i]
            if closed[neighbor] == 1:
                continue

            tentative_g = g_score[current] + 1
            if tentative_g < g_score[neighbor]:
                came_from[neighbor] = current
                g_score[neighbor] = tentative_g
                f_score[neighbor] = tentative_g + heuristic(neighbor, goal, w)

                if not contains(open_set, neighbor):
                    open_set.append(neighbor)

    return -1


def make_maze(w, h):
    grid = [0] * (w * h)
    col = 4
    wall_num = 0
    while col < w - 1:
        for row in range(h):
            if wall_num % 2 == 0:
                if row > 1:
                    grid[row * w + col] = 1
            else:
                if row < h - 2:
                    grid[row * w + col] = 1
        col += 4
        wall_num += 1
    return grid


print("=== A* Pathfinding Stress Test ===")
print()

# Small grid
print(f"Grid {SMALL}x{SMALL} ({SMALL * SMALL} cells):")
grid1 = make_maze(SMALL, SMALL)
total_path1 = 0
runs1 = 0
for sy in range(6):
    for sx in range(5):
        s = (sy * SMALL // 6) * SMALL + (sx * SMALL // 5)
        g = (SMALL - 1) * SMALL + SMALL - 1
        path_len = astar(grid1, SMALL, SMALL, s, g)
        if path_len > 0:
            total_path1 += path_len
        runs1 += 1
print(f"  {runs1} pathfinds completed, total path length: {total_path1}")

# Medium grid
print(f"Grid {MEDIUM}x{MEDIUM} ({MEDIUM * MEDIUM} cells):")
grid2 = make_maze(MEDIUM, MEDIUM)
total_path2 = 0
runs2 = 0
for sy in range(5):
    for sx in range(4):
        s = (sy * MEDIUM // 5) * MEDIUM + (sx * MEDIUM // 4)
        g = (MEDIUM - 1) * MEDIUM + MEDIUM - 1
        path_len = astar(grid2, MEDIUM, MEDIUM, s, g)
        if path_len > 0:
            total_path2 += path_len
        runs2 += 1
print(f"  {runs2} pathfinds completed, total path length: {total_path2}")

# Large grid
print(f"Grid {LARGE}x{LARGE} ({LARGE * LARGE} cells):")
grid3 = make_maze(LARGE, LARGE)
total_path3 = 0
runs3 = 0
for sy in range(4):
    for sx in range(3):
        s = (sy * LARGE // 4) * LARGE + (sx * LARGE // 3)
        g = (LARGE - 1) * LARGE + LARGE - 1
        path_len = astar(grid3, LARGE, LARGE, s, g)
        if path_len > 0:
            total_path3 += path_len
        runs3 += 1
print(f"  {runs3} pathfinds completed, total path length: {total_path3}")

# Single huge pathfind
print()
print(f"Single long pathfind on {LARGE}x{LARGE}:")
long_path = astar(grid3, LARGE, LARGE, 0, (LARGE - 1) * LARGE + LARGE - 1)
print(f"  Path length: {long_path}")

print()
print("=== Done ===")
