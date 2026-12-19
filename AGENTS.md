# Terminal Execution Rules

## Command execution

- Never execute interactive commands.
- Always provide explicit input files or directories to grep, awk, sed, rg, and similar commands.
- Never allow commands to wait for stdin unless explicitly required.
- Redirect stdin from /dev/null for non-interactive commands when appropriate.
- Use timeout for potentially blocking commands.
- Disable pagers and interactive prompts.

## Exit code handling

- grep and rg exit code 1 means no matches were found. This is a valid result, not an execution error.
- Do not retry a successful command solely because its output is empty.
- Interpret exit codes according to the specific command documentation.

## Loop prevention

- Never execute an identical command twice without a relevant change in system state.
- Allow no more than two attempts to achieve the same operation.
- If both attempts fail, stop and analyze the failure.
- Switch to an alternative tool or approach instead of repeatedly modifying command syntax.
- If no progress can be made, report the blocker to the user.

## Output management

- Limit terminal output to 200 lines unless more output is explicitly required.
- Exclude binary files, .git, node_modules, build artifacts, and virtual environments from recursive searches.
- Prefer native agent file-search and file-reading tools over terminal commands.
- Prefer ripgrep (rg) over recursive grep when available.
- Never repeat a search if its existing results are sufficient.

## Task completion

- Do not perform redundant verification.
- Do not repeat completed steps.
- Stop executing tools once the requested task is complete.