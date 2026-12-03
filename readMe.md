# 우범윤 선생님을 위한 실행 안내 (이건 임영민이 썼습니다):
쓴 사람:
임영민: 
- dns_server.c/h + system_dns.c/h
- gui.c/h의 구조/메인 부분 + gui.c의 DNS 서버 부분 부분 + .css
- main.c
- errors.h
- print_errors.c
- agents.md/readMe.md/Makefile/.gitignore
- 파일 구조 (폴더 등)
김지오: 
- app_state.c/h, types.h
- query_filter.c/h
- gui.c의 Blacklist/Whitelist/Settings/Log 부분
- List/Log/Settings 폴더 속 파일


0. app.exe가 repo에 **있다면** 그냥 실행 (최신 버전은 아래 1\~8 안 해도 될 수 있음)
(1\~5: app.exe가 없을 때)
1. ```pacman -S mingw-w64-ucrt-x86_64-gtk4```를 UCRT64에서 실행시켜서 gtk4 설치
2. ```pacman -S mingw-w64-ucrt-x86_64-make```를 UCRT64에서 실행시켜서 make 설치
3. ```C:\msys64\ucrt64\bin```를 Windows PATH에 넣음 
4. Ad-DNS-Project 디렉토리 가서 mingw32-make 실행
5. ```./app.exe``` 실행
(6~8: DNS 서버가 안 바뀔 때)
6. DNS 서버를 바꾸기 위해 
    ```
    Set-DnsClientServerAddress -InterfaceAlias "Wi-Fi" -ServerAddresses 127.0.0.1

    ipconfig /flushdns
    ``` 
    실행
6-1. **__위가 안 된다면__** Win+R services.msc를 연 다음
    Host Network Service에 Properties에서 Startup: Disabled로 바꾸기
    관리자 PowerShell에서 ```net stop SharedAccess``` 실행
7. 브라우저에서 활용할거면 DNS-over-HTTPS 끄기 (크롬에선 secure DNS)
8. **중요** 
    
    DNS 서버 다시 바꾸기 위해 
    ```
    Set-DnsClientServerAddress -InterfaceAlias "Wi-Fi" -ResetServerAddresses
    ipconfig /flushdns
    ``` 
    실행
