<?php
declare(strict_types=1);

$token = '';    // 必填：只读令牌，与 ESP32 Config.h 的 todoReadToken 一致
$category = ''; // 选填：分类名称，例如「学习」，留空读取全部分类

require __DIR__ . '/lib/core.php';
require __DIR__ . '/lib/tasks.php';
require __DIR__ . '/lib/feed.php';

header('Cache-Control: no-store');
header('X-Content-Type-Options: nosniff');

if (($_SERVER['REQUEST_METHOD'] ?? '') !== 'GET') {
    header('Allow: GET');
    tl_json(['error' => 'method_not_allowed'], 405);
}

if ($token === '') {
    tl_json(['error' => 'feed_not_configured'], 503);
}
if (!hash_equals($token, (string) ($_SERVER['HTTP_X_DECISION_TOKEN'] ?? ''))) {
    tl_json(['error' => 'unauthorized'], 401);
}

/** @return array{key:string,parent:string,child:?string,due_at:int,pinned:bool} */
function decision_candidate(array $parent, ?array $child, DateTimeImmutable $due, ?string $date = null): array
{
    $key = $child === null ? 't' . $parent['id'] : 's' . $child['id'];
    return [
        'key' => $date === null ? $key : $key . '@' . $date,
        'parent' => mb_substr((string) $parent['title'], 0, 64, 'UTF-8'),
        'child' => $child === null ? null : mb_substr((string) $child['title'], 0, 64, 'UTF-8'),
        'due_at' => $due->getTimestamp(),
        'pinned' => (bool) $parent['pinned'],
    ];
}

try {
    $weekTo = max(0, (int) cfg('front.week_to', 7));
    $today = tl_today();
    $end = $today->modify("+$weekTo days");
    $category = trim($category);
    $parents = tl_tasks(['tracked' => true, 'not_done' => true]);
    if ($category !== '') {
        $parents = array_values(array_filter($parents, static fn (array $task): bool =>
            ($task['category_name'] ?? '') === $category));
    }

    $occurrences = tl_occurrence_map(array_column($parents, 'id'), tl_ymd($today), tl_ymd($end));
    $children = tl_due_subitems_by_task($today, $end, $parents, $occurrences);
    $candidates = [];
    foreach ($parents as $parent) {
        $repeating = tl_task_repeat($parent) !== null;
        // 对重复主任务保留窗口内最近的未完成发生，避免一种任务占满候选。
        $day = $repeating
            ? tl_next_open_occurrence($parent, $today, $end, $occurrences)
            : ($parent['due_date'] ?? null);
        if ($day !== null && $day >= tl_ymd($today) && $day <= tl_ymd($end)) {
            $due = tl_parse_due(['due_date' => $day, 'due_time' => $parent['due_time']]);
            if ($due !== null) {
                $candidates[] = decision_candidate($parent, null, $due, $repeating ? $day : null);
            }
        }

        foreach ($children[(int) $parent['id']] ?? [] as $child) {
            $due = tl_parse_due($child);
            if ($due !== null) {
                $candidates[] = decision_candidate($parent, $child, $due, $repeating ? $child['due_date'] : null);
            }
        }
    }

    usort($candidates, static fn (array $a, array $b): int =>
        [(int) !$a['pinned'], $a['due_at'], (int) ($a['child'] === null), $a['key']]
        <=> [(int) !$b['pinned'], $b['due_at'], (int) ($b['child'] === null), $b['key']]);

    tl_json(['version' => 1, 'week_to' => $weekTo, 'tasks' => array_slice($candidates, 0, 12)]);
} catch (Throwable $error) {
    error_log('decision-feed: ' . $error->getMessage());
    tl_json(['error' => 'feed_unavailable'], 500);
}
