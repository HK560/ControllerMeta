# resolve_version.ps1
# 统一解析与计算版本号（支持正式版 x.y.z 与 RC 版 x.y.z-rc.n）。
# 供 gen_build_info.ps1、set_version.ps1、publish_steam.ps1、verify.ps1、verify_backend.ps1 复用。

function ConvertFrom-AppVersion {
    [CmdletBinding()]
    param(
        [Parameter(Mandatory)]
        [string]$Version
    )

    $trimmed = $Version.Trim()
    if ($trimmed -notmatch '^(?<major>\d+)\.(?<minor>\d+)\.(?<patch>\d+)(?:-(?<pre>[0-9A-Za-z.-]+))?$') {
        throw "Invalid version format '$Version'. Expected x.y.z or x.y.z-rc.n"
    }

    $major = [int]$Matches.major
    $minor = [int]$Matches.minor
    $patch = [int]$Matches.patch
    $pre = if ($Matches.ContainsKey('pre') -and $Matches.pre) { [string]$Matches.pre } else { '' }

    $rcNumber = $null
    if ($pre -match '^rc\.(\d+)$') {
        $rcNumber = [int]$Matches[1]
    }

    return [pscustomobject]@{
        Version  = $trimmed
        Core     = "$major.$minor.$patch"
        Major    = $major
        Minor    = $minor
        Patch    = $patch
        Pre      = $pre
        RcNumber = $rcNumber
    }
}

function Resolve-TargetAppVersion {
    [CmdletBinding()]
    param(
        [Parameter(Mandatory)]
        [string]$BaseVersion,

        [switch]$Rc,

        [string]$RcVersion = ''
    )

    $parsed = ConvertFrom-AppVersion -Version $BaseVersion

    if (-not [string]::IsNullOrWhiteSpace($RcVersion)) {
        $manual = $RcVersion.Trim()

        # 纯数字 N 或 rc.N：在基准版本（正式版 minor+1.0，或当前已是 rc 则保持 core）上指定 rc 序号
        if ($manual -match '^(?:rc\.)?(?<num>\d+)$') {
            $num = [int]$Matches.num
            if ($num -lt 1) {
                throw "RC number must be >= 1 (got '$RcVersion')."
            }
            $core = if ($parsed.Pre) {
                $parsed.Core
            } else {
                "$($parsed.Major).$($parsed.Minor + 1).0"
            }
            return "$core-rc.$num"
        }

        # 完整版本号 x.y.z-rc.n（或任意合法 SemVer x.y.z[-pre]）
        $validated = ConvertFrom-AppVersion -Version $manual
        return $validated.Version
    }

    if ($Rc) {
        if ($null -ne $parsed.RcNumber) {
            return "$($parsed.Core)-rc.$($parsed.RcNumber + 1)"
        }
        if ($parsed.Pre) {
            return "$($parsed.Core)-rc.1"
        }
        return "$($parsed.Major).$($parsed.Minor + 1).0-rc.1"
    }

    return $parsed.Version
}
