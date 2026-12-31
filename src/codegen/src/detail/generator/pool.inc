    std::string emitPoolNew(const NewExpr&, const WorkerSite&);
    std::string emitPoolCall(const CallExpr&, const MemberExpr&, const Type&);
    std::optional<Type> poolCallType(const CallExpr&, const Type&) const;
    std::optional<Type> poolMemberType(const Type&, const std::string&) const;
    std::string poolMemberText(const MemberExpr&);
    std::string poolOptions(const Expr&, bool);
    std::string poolCallback(const ArrowFunction&, const Type&, const Type&,
                             const std::string&, const std::string&);
