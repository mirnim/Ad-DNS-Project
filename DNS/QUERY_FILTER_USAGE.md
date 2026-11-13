# DNS 쿼리 필터 사용법

`query_filter.h`/`query_filter.c`는 블랙/화이트리스트 검사, 필터 on/off 확인,
접속 기록(`record_log_push`) 적재를 전부 안에서 처리합니다.
`dns_server.c`는 **함수 하나만 호출**하면 됩니다 — 내부 구현을 몰라도 됩니다.

## 호출 방법

```c
#include "query_filter.h"

bool allowed = dns_query_is_allowed(query, query_len);
if (!allowed) {
    return ERR_QUERY_BLOCKED; // 또는 차단용 0.0.0.0 응답 생성
}
```

- **입력**: 수신한 raw DNS 쿼리 패킷(`query`)과 길이(`query_len`)
- **반환값**: `true`면 상위 DNS로 그대로 전달, `false`면 차단
- 내부에서 QNAME 추출 → 화이트리스트 확인 → (필터 활성화 시) 블랙리스트 확인 →
  `record_log_push`로 접속 기록 큐에 적재까지 전부 처리됩니다.
- 패킷을 파싱할 수 없는 경우에도 안전하게 `false`(차단)를 반환합니다.

## `dns_server.c`에 붙이는 법

`dns_handle_query()` 맨 앞에 아래 두 줄만 있으면 됩니다:

```c
#include "query_filter.h"
...
static ErrorEnum dns_handle_query(const char *query, int query_len, char *reply, int reply_size, int *reply_len) {
    if (query_len < 12) return ERR_INVALID_FORMAT;

    if (!dns_query_is_allowed(query, query_len)) {
        return ERR_QUERY_BLOCKED;
    }
    ...
```

그 외에는 `dns_server.c`를 건드릴 필요가 없습니다.
