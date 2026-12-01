# Getting started with mailxt

mailxt is one script library. Put `src/mailxt.livecodescript` where your app can reach it
and start using it:

```livecodescript
start using stack (specialFolderPath("resources") & "/mailxt.livecodescript")
```

or install it as a library from the extensions site, or paste the whole file into a stack's
script. Nothing else is needed: it uses the engine's own sockets. It runs in OXT-Beyond,
HyperXTalk and LiveCode Community 9, on desktop and mobile. It does not run in a web page.

Every command that talks to a server leaves an error in `the result` (text that begins
"mailxt:") and its answer in `it`. Check the result after each one.

## 1. An account

An account is an array. The easy way is `mailAccount`, which fills in a provider's servers:

```livecodescript
put mailAccount("gmail", "smtp", "shop@gmail.com", tAppPassword) into tAccount
```

Or write it yourself:

| Key | Meaning |
|---|---|
| `host`, `port` | the server; the port defaults from `security` (SMTP 465 or 587, IMAP 993 or 143) |
| `security` | `tls` (encrypted from the start, ports 465 and 993), `starttls` (587 and 143) or `none` |
| `user` | the sign-in name, usually the address |
| `password` | a password or an app password |
| `token` | an OAuth2 access token, used in place of the password |
| `verify` | `false` accepts any server certificate (for a test server; never for real mail) |
| `timeout` | how long one answer may take, in milliseconds (30000) |
| `helo` | the name the client gives an SMTP server (`[127.0.0.1]`) |
| `allowInsecureAuth` | `true` lets a password go over `security` `none` (refused otherwise) |

A server certificate is checked against the host name you gave. A private server with its
own certificate authority: set `the sslCertificates` to that authority's PEM file. That
REPLACES the system's list, so set it back when you are done.

### Gmail and Microsoft 365

Both refuse plain passwords. You have two ways in:

- **An app password** (Gmail with 2-Step Verification on: Google Account > Security > App
  passwords; Microsoft only where an administrator allows them). Use it as `password`.
- **OAuth2**, the way Google and Microsoft want apps to sign in. Register your app once:
  in the Google Cloud console a "Desktop app" OAuth client, with the scope
  `https://mail.google.com/`; in the Microsoft Entra admin center an app registration with
  the "Mobile and desktop applications" platform, the redirect `http://localhost`, and the
  delegated permissions `SMTP.Send`, `IMAP.AccessAsUser.All` and `offline_access`. Then:

```livecodescript
mailOAuthSignIn "gmail", kClientID, kClientSecret
if the result is not empty then
   answer error the result
   exit mouseUp
end if
put it into tTokens   -- keep tTokens["refresh_token"] somewhere safe
put mailAccount("gmail", "smtp", "shop@gmail.com", , tTokens["access_token"]) into tAccount
```

The person signs in in their own browser; the page then sends the browser back to a
one-time listener on 127.0.0.1. Your app keeps running while it waits (`mailOAuthCancel`
stops it). An access token lasts about an hour: when `the seconds` passes
`tTokens["expires_at"]`, `mailOAuthRefresh` turns the refresh token into a new one without
asking the person again.

Microsoft's SMTP server takes only STARTTLS on port 587, and `mailProvider("microsoft")`
says so; Gmail's is implicit TLS on 465.

## 2. Send a message

```livecodescript
put "Shop <shop@example.com>" into tMessage["from"]
put "Ada Lovelace <ada@example.com>" into tMessage["to"]
put "accounts@example.com" into tMessage["bcc"]
put "Your invoice 1042" into tMessage["subject"]
put "Hello Ada," & return & "your invoice is attached." into tMessage["text"]
put "<p>Hello Ada,</p><p>your invoice is attached.</p>" into tMessage["html"]
mailAttachFile tMessage, tFolder & "/invoice-1042.pdf"
mailSend tAccount, tMessage
if the result is not empty then answer error the result
```

- `to`, `cc` and `bcc` take one address or many, separated by commas, semicolons or lines.
- Give `text`, `html` or both; with both, each reader shows the one it prefers.
- `mailAttachData tMessage, tData, "orders.csv"` attaches data you built in the app.
- A picture the HTML shows: `mailAttachFile tMessage, tLogo, , , "logo"`, and in the HTML
  `<img src="cid:logo">`.
- `mailCompose(tMessage)` gives the finished message without sending it: write it to a
  `.eml` file and any mail program opens it.

For many messages, open one connection:

```livecodescript
mailSmtpOpen tAccount
if the result is not empty then exit sendAll
put it into tSmtp
repeat for each line tCustomer in tCustomers
   -- build tMessage for this customer
   mailSmtpSend tSmtp, tMessage
   if the result is not empty then put tCustomer & ":" && the result & return after tFailed
end repeat
mailSmtpClose tSmtp
```

If the server refuses any one recipient of a message, that message is not sent at all.

## 3. Read a mailbox

```livecodescript
mailImapOpen mailAccount("gmail", "imap", "shop@gmail.com", tAppPassword)
if the result is not empty then exit readMail
put it into tImap
mailImapSelect tImap, "INBOX"
mailImapSearch tImap, "UNSEEN"
repeat for each line tUid in it
   mailImapFetch tImap, tUid
   put mailParse(it) into tMail
   -- tMail["from"], tMail["subject"], tMail["text"], tMail["html"],
   -- tMail["attachments"][1]["name"], ...["data"]
end repeat
mailImapSetFlags tImap, tUidsDone, "\Seen", true
mailImapClose tImap
```

`mailImapList` reads only the headers of many messages at once (for an inbox list), and
marks nothing as read. `mailImapFolders` lists the folders, with the special-use flags
(`\Sent`, `\Trash`, ...) that tell you which is which whatever their names.
`mailImapMove` moves messages; `mailImapCommand` sends any other IMAP command.

## 4. When something goes wrong

Every error begins "mailxt:" and says what happened. The common ones:

| The result says | What to do |
|---|---|
| `the server refused the user name or password` | check them; Gmail and Microsoft need an app password or OAuth2 |
| `the server refused the OAuth2 token` | the token has run out: `mailOAuthRefresh`, or sign in again |
| `... failed while starting TLS: -Error with certificate ...` | the server's certificate is not trusted, or names another host |
| `no answer from ... while ...` | the server stopped answering within the timeout |
| `refusing to send a password or token over a connection that is not encrypted` | use `tls` or `starttls` |
| `nothing was sent; the server refused: ...` | a recipient was refused; fix it and send again |

`mailSetLog true` keeps a log of the conversation with the server (passwords and tokens are
never written to it); `mailLog()` returns it.

## 5. Testing without sending real mail

Point the account at a test server (MailHog, Mailpit, or `tools/mailservers.py` in this
member) and send to `@example.test` addresses, which belong to nobody. The example
`examples/send-invoices.livecodescript` starts in dry-run mode and writes `.eml` files
instead of sending.
