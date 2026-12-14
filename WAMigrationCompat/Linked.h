// Only inspect the open private chat on explicit request. Keep no message objects.
@interface NSObject (WAMCLinked)
- (id)lastMessage;
- (id)messageID;
- (BOOL)isFromMe;
- (id)fromRemoteDeviceJID;
@end
static NSString *shortCode(NSData *digest) {
    if (digest.length < 4) return @"unavailable";
    const unsigned char *p = digest.bytes;
    return [NSString stringWithFormat:@"%02X%02X%02X%02X",p[0],p[1],p[2],p[3]];
}
static NSString *localRecord(UIViewController *vc) {
    @try {
        id session = [openChat(vc) chatSession];
        if (!session || ![session isIndividualChat] || [session isMessageYourself]) return @"Open a private chat";
        id item = [session lastMessage];
        if (![item isKindOfClass:NSClassFromString(@"WAMessage")]) return @"Latest record unavailable";
        id key = [item messageID];
        if (![key isFromMe]) return @"Latest message is incoming";
        NSData *digest = digestOf([key stanzaID]);
        if (!digest) return @"Message ID unavailable";
        id status = [item valueForKey:@"messageStatus"];
        NSString *value = [status isKindOfClass:NSNumber.class] ? [status stringValue] : @"unknown";
        return [NSString stringWithFormat:@"Latest outgoing %@ • status %@",shortCode(digest),value];
    } @catch (NSException *exception) { return @"Latest record unavailable"; }
}
static BOOL (*handleOriginal)(id,SEL,id);
static void (*discardOriginal)(id,SEL,id,long long);
static atomic_bool linkedActive;
static NSUInteger linkedEpoch;
static NSArray *linkedEvents;
static void inspectLinked(id connection,id wrapper,BOOL discarded,long long reason) {
    if (!linkedActive) return;
    @try {
        NSUInteger epoch;
        @synchronized(traceLock) { epoch = linkedEpoch; }
        id stanza = [wrapper respondsToSelector:@selector(stanza)] ? [wrapper stanza] : wrapper;
        if (![stanza isKindOfClass:NSClassFromString(@"XMPPMessageStanza")]) return;
        id sender = [[stanza fromRemoteDeviceJID] userJID];
        id provider = [[connection userContext] accountProvider];
        if (!sender || ![provider isEqualToSelfUserJID:sender]) return;
        NSData *digest = digestOf(textAttr(stanza,@"id"));
        if (!digest) return;
        NSString *outcome = discarded ? [NSString stringWithFormat:@"drop %lld",reason] : @"arrived";
        NSString *line = [NSString stringWithFormat:@"%@ %@",shortCode(digest),outcome];
        @synchronized(traceLock) {
            if (!linkedActive || epoch != linkedEpoch || [linkedEvents containsObject:line]) return;
            linkedEvents = [linkedEvents arrayByAddingObject:line];
            if (linkedEvents.count > 4) linkedEvents = [linkedEvents subarrayWithRange:NSMakeRange(1,4)];
        }
    } @catch (NSException *exception) { /* Always let the app handle the stanza. */ }
}
static BOOL handleLinked(id obj,SEL cmd,id wrapper) {
    inspectLinked(obj,wrapper,NO,0);
    return handleOriginal(obj,cmd,wrapper);
}
static void discardLinked(id obj,SEL cmd,id wrapper,long long reason) {
    inspectLinked(obj,wrapper,YES,reason);
    discardOriginal(obj,cmd,wrapper,reason);
}
static void startLinked(void) {
    NSUInteger epoch;
    @synchronized(traceLock) {
        epoch = ++linkedEpoch;
        linkedEvents = @[];
        linkedActive = YES;
    }
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW,90*NSEC_PER_SEC),dispatch_get_main_queue(),^{
        @synchronized(traceLock) { if (epoch == linkedEpoch) linkedActive = NO; }
    });
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW,180*NSEC_PER_SEC),dispatch_get_main_queue(),^{
        @synchronized(traceLock) { if (epoch == linkedEpoch) linkedEvents = nil; }
    });
}
static NSString *linkedReport(void) {
    @synchronized(traceLock) {
        if (!linkedEvents) return @"";
        return [NSString stringWithFormat:@"\nLinked watch %@ • %@",linkedActive?@"active":@"ended",
            linkedEvents.count ? [linkedEvents componentsJoinedByString:@", "] : @"no copy seen"];
    }
}

static void (*earlyOriginal)(id,SEL,id);
static void earlyLinked(id obj,SEL cmd,id wrapper) {
    inspectLinked(obj,wrapper,NO,0);
    earlyOriginal(obj,cmd,wrapper);
}
