"""Stress Test: A* Pathfinding (XL) - Python equivalent
Larger grids with more pathfinds.
Use `time python3 stress_astar_xl.py` to benchmark.
"""

SIZE_A = 300
SIZE_B = 500
SIZE_C = 700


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


print("=== A* Pathfinding Stress Test (XL) ===")
print()

# 300x300: 40 runs
print(f"Grid {SIZE_A}x{SIZE_A} ({SIZE_A * SIZE_A} cells), 40 pathfinds:")
grid1 = make_maze(SIZE_A, SIZE_A)
total_path1 = 0
runs1 = 0
for i in range(40):
    sx = (i * 7) % SIZE_A
    s = sx
    g = (SIZE_A - 1) * SIZE_A + SIZE_A - 1
    path_len = astar(grid1, SIZE_A, SIZE_A, s, g)
    if path_len > 0:
        total_path1 += path_len
    runs1 += 1
print(f"  {runs1} pathfinds completed, total path length: {total_path1}")

# 500x500: 15 runs
print(f"Grid {SIZE_B}x{SIZE_B} ({SIZE_B * SIZE_B} cells), 15 pathfinds:")
grid2 = make_maze(SIZE_B, SIZE_B)
total_path2 = 0
runs2 = 0
for i in range(15):
    sx = (i * 11) % SIZE_B
    s = sx
    g = (SIZE_B - 1) * SIZE_B + SIZE_B - 1
    path_len = astar(grid2, SIZE_B, SIZE_B, s, g)
    if path_len > 0:
        total_path2 += path_len
    runs2 += 1
print(f"  {runs2} pathfinds completed, total path length: {total_path2}")

# 700x700: 4 runs
print(f"Grid {SIZE_C}x{SIZE_C} ({SIZE_C * SIZE_C} cells), 4 pathfinds:")
grid3 = make_maze(SIZE_C, SIZE_C)
total_path3 = 0
runs3 = 0
for i in range(4):
    sx = (i * 13) % SIZE_C
    s = sx
    g = (SIZE_C - 1) * SIZE_C + SIZE_C - 1
    path_len = astar(grid3, SIZE_C, SIZE_C, s, g)
    if path_len > 0:
        total_path3 += path_len
    runs3 += 1
print(f"  {runs3} pathfinds completed, total path length: {total_path3}")

print()
print("=== Done ===")
