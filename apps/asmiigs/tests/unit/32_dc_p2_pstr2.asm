* Test DC.P2 directive (2-byte length prefix Pascal strings)
* Rosetta extension

        ORG $2000

* DC.P - 1-byte length prefix
str1    DC.P "Hello"           ; Length=5, outputs: 05 48 65 6C 6C 6F

* DC.P2 - 2-byte length prefix (little-endian)
str2    DC.P2 "World"          ; Length=5, outputs: 05 00 57 6F 72 6C 64

* Longer string
str3    DC.P2 "This is a longer test string"

        END
